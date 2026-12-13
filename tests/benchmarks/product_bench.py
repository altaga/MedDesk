"""Benchmarks of the MedDesk services on the target, with the simulators on this computer.

    python tests/benchmarks/product_bench.py --ssh <target> --target-host <address> --out <dir> \
        --phases baseline starved restart offline

The target needs the repository in ~/meddesk with a finished build, and passwordless sudo. The offline
phase blocks all traffic outside the local network with the target's packet filter for the length of
the run, checks every few minutes that the internet is unreachable, and lifts the filter afterwards.
Raw logs are written to --out; the summary is printed and saved as summary.json.
"""

import argparse
import json
import re
import statistics
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser()
parser.add_argument("--ssh", required=True)
parser.add_argument("--target-host", required=True)
parser.add_argument("--out", required=True)
parser.add_argument("--phases", nargs="+", default=["baseline", "starved", "restart", "offline"])
parser.add_argument("--kills", type=int, default=100)
parser.add_argument("--restart-only", nargs="+", help="limit the restart phase to these cases")
parser.add_argument("--offline-seconds", type=int, default=1800)
args = parser.parse_args()
out = Path(args.out)
out.mkdir(parents=True, exist_ok=True)
summary = {}


def remote(command, timeout=120):
    result = subprocess.run(["ssh", "-o", "ConnectTimeout=10", "-o", "ServerAliveInterval=15", args.ssh, command],
                            capture_output=True, text=True, timeout=timeout, stdin=subprocess.DEVNULL)
    if result.returncode != 0:
        raise RuntimeError(f"{command}: {result.stdout[-500:]} {result.stderr[-500:]}")
    return result.stdout


def target(command, timeout=120):
    return remote(f"cd meddesk && sudo on -p 45 sh tests/benchmarks/target.sh {command}", timeout)


def simulate(seconds, *extra):
    return subprocess.Popen([sys.executable, "-m", "meddesk_sim", "--host", args.target_host,
                             "--duration", str(seconds), *extra],
                            cwd=ROOT / "tests" / "simulators", stdout=subprocess.PIPE, text=True)


def finish(sim, timeout):
    text, _ = sim.communicate(timeout=timeout)
    counts = {name: int(count) for name, count in re.findall(r"^(\w+): sent (\d+)", text, re.M)}
    # Sends that failed on this computer. Outside the restart phase, any of these spoils a run.
    for name, count in re.findall(r"^(\w+): (\d+) \w+ could not be sent", text, re.M):
        counts[f"{name}_not_sent"] = int(count)
    return counts


def collect(label, sent):
    target("stop")
    log = remote("cat meddesk/run.log", 120)
    dump = remote("cd meddesk && sudo ./build/md_dump data/test-recordings/*.mdr", 600)
    (out / f"{label}.run.log").write_text(log, encoding="utf-8")
    (out / f"{label}.dump.txt").write_text(dump, encoding="utf-8")
    result = {"sent": sent, "checksums_ok": "STOPPED AT" not in dump and "all checksums ok" in dump, "signals": {}}
    for device, signal, samples, marks, gap in re.findall(
            r"device (\d+) signal (\d+): samples=(\d+) unavailable_marks=(\d+) max_gap=([\d.]+) ms", dump):
        row = result["signals"].setdefault(f"d{device}s{signal}", {"samples": 0, "marks": 0, "max_gap_ms": 0.0})
        row["samples"] += int(samples)
        row["marks"] += int(marks)
        row["max_gap_ms"] = max(row["max_gap_ms"], float(gap))
    result["publish_us"] = {
        name: {"n": int(n), "p50": int(a), "p99": int(b), "p999": int(c), "max": float(d)}
        for name, n, a, b, c, d in re.findall(
            r"(\w+): publish_us n=(\d+) p50<=(\d+) p99<=(\d+) p999<=(\d+) max=([\d.]+)", log)}
    result["recovery_ms"] = [float(x) for x in re.findall(r"supervisor ecg healthy after ([\d.]+) ms", log)][1:]
    result["stale_ms"] = [float(x) for x in re.findall(r"ecg: stream UNAVAILABLE \(no data for (\d+) ms\)", log)]
    result["hang_kills"] = re.findall(r"supervisor (\w+) stopped sending heartbeats", log)
    result["supervisor_delays"] = log.count("supervisor was delayed")
    result["dropped"] = sum(int(x) for x in re.findall(r"dropped=(\d+)", log))
    return result


def spread(values):
    if not values:
        return None
    ordered = sorted(values)
    return {"n": len(ordered), "median": round(statistics.median(ordered), 3),
            "p99": ordered[min(len(ordered) - 1, int(len(ordered) * 0.99))], "max": ordered[-1],
            "over_10ms": sum(v > 10 for v in ordered)}


def baseline():
    """Idle system: acquisition rate, publish latency, silence detection, CPU and memory."""
    target("start")
    sim = simulate(120, "--ecg-pause", "60", "70")
    time.sleep(45)
    first = target("sample")
    time.sleep(30)
    second = target("sample")
    sent = finish(sim, 120)
    time.sleep(3)
    result = collect("baseline", sent)
    (out / "baseline.sample.txt").write_text(first + "---- 30 s later\n" + second, encoding="utf-8")
    return result


def starved():
    """R1: the recorder is placed at priority 14 and starved by load at 20; the network stack (21) and
    the adapters (30) stay above the load."""
    target("start starved")
    sim = simulate(95)
    time.sleep(5)
    target("load-delayed 20 60")
    time.sleep(75)                          # SSH gets no CPU while the load runs
    # Evidence that the load really ran: the CPU time it says it consumed.
    evidence = remote("cat meddesk/data/bench/load.txt").strip()
    sent = finish(sim, 200)
    time.sleep(8)
    result = collect("starved", sent)
    result["load"] = evidence
    return result


def restart():
    """Adapter restarts: idle, under a load below every service (priority 10), and under a load above
    ordinary processes but below the network stack and the services (20). Loss on the other streams."""
    results = {}
    for label, priority in (("restart-idle", 0), ("restart-load10", 10), ("restart-load20", 20)):
        if args.restart_only and label not in args.restart_only:
            continue
        target("start")
        seconds = args.kills * 3 + 40
        sim = simulate(seconds)
        time.sleep(5)
        if priority > 10:
            # SSH (priority 10) gets no CPU under this load: leave the loop running and come back later.
            remote(f"cd meddesk && sudo on -p 45 sh -c 'nohup sh tests/benchmarks/target.sh kills {args.kills} "
                   f"{priority} </dev/null >/dev/null 2>&1 &'")
            sent = finish(sim, seconds + 200)
        else:
            target(f"kills {args.kills} {priority}", timeout=seconds + 200)
            sent = finish(sim, seconds + 200)
        time.sleep(5)
        result = collect(label, sent)
        result["recovery"] = spread(result.pop("recovery_ms"))
        result["loop"] = remote("cat meddesk/data/bench/load.txt").strip()
        results[label] = result
    return results


def offline():
    """Continuous run with the target cut off from the internet."""
    target("start")
    note = target(f"offline {args.offline_seconds + 240}")
    samples = []
    try:
        sim = simulate(args.offline_seconds)
        started = time.monotonic()
        while sim.poll() is None and time.monotonic() - started < args.offline_seconds - 60:
            time.sleep(300 if args.offline_seconds > 600 else 30)
            state = target("internet").strip()
            samples.append(f"t={time.monotonic() - started:.0f}s {state}\n" + target("sample"))
            (out / "offline.samples.txt").write_text("\n".join(samples), encoding="utf-8")
        sent = finish(sim, args.offline_seconds + 120)
        samples.append("end " + target("internet").strip())
        (out / "offline.samples.txt").write_text("\n".join(samples), encoding="utf-8")
        time.sleep(5)
        result = collect("offline", sent)
    finally:
        print(target("online").strip(), flush=True)
    result["note"] = note.strip()
    result["seconds"] = args.offline_seconds
    result["internet_checks"] = re.findall(r"internet=(\w+)", "\n".join(samples))
    return result


for phase in args.phases:
    print(f"== {phase}", flush=True)
    try:
        summary[phase] = {"baseline": baseline, "starved": starved, "restart": restart, "offline": offline}[phase]()
    except Exception as error:  # keep what the other phases produce
        summary[phase] = {"error": str(error)[:800]}
        for _ in range(12):                 # wait out any load still running, then clean up
            try:
                target("stop")
                break
            except Exception:
                time.sleep(10)
    (out / "summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
    print(json.dumps(summary[phase], indent=1), flush=True)
