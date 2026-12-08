"""Checks that every interruption longer than a stream's limit is written to the recording.

    sudo python3 tests/integration/silent_streams.py [--bin build]

Runs on the QNX target, as root, from the repository copy, with MedDesk stopped: it starts its own
supervisor, recorder and ECG adapter in a temporary directory, plays the instrument itself over the
loopback interface and reads the resulting recording. No other computer is needed.
"""

import argparse
import os
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
import export_fhir as recording     # noqa: E402  the reader of the recording format

PORT, STALE_MS = 5001, 1500
failures = 0


def check(ok, what):
    global failures
    print(("ok    " if ok else "FAIL  ") + what)
    failures += not ok


def pids(name):
    found = []
    for entry in os.listdir("/proc"):
        if not entry.isdigit():
            continue
        try:
            program = Path(f"/proc/{entry}/cmdline").read_bytes().split(b"\0")[0]
        except OSError:
            continue
        if program.decode(errors="replace").rsplit("/", 1)[-1] == name:
            found.append(int(entry))
    return found


class Instrument(threading.Thread):
    """Sends ECG samples at 250/s while `sending`, reconnecting when the adapter is replaced."""

    def __init__(self):
        super().__init__(daemon=True)
        self.sending, self.done = threading.Event(), threading.Event()

    def run(self):
        link, sequence = None, 0
        while not self.done.is_set():
            time.sleep(0.004)
            if not self.sending.is_set():
                continue
            try:
                if link is None:
                    link = socket.create_connection(("127.0.0.1", PORT), timeout=0.5)
                    link.sendall(b"HELLO MDSIM1 ecg simulated=1\n")
                link.sendall(f"ECG {sequence} 0.1000 72.0\n".encode())
                sequence += 1
            except OSError:
                if link is not None:
                    link.close()
                link = None
                time.sleep(0.02)


def read(directory):
    """Returns the measurements saved so far as (timestamp_ns, signal, unavailable)."""
    rows = []
    for path in sorted(directory.glob("*.mdr")):
        try:
            for kind, payload in recording.read_records(str(path)):
                if kind == recording.REC_MEASUREMENT:
                    ts, _, signal_id, _, quality, _ = recording.MEASUREMENT.unpack(payload)
                    rows.append((ts, signal_id, quality == recording.UNAVAILABLE))
        except recording.Damaged:
            pass                    # the recorder is still writing the last record
    return rows


def interruption(directory, instrument, label, kill, quiet):
    """Streams, optionally silences the instrument and kills the adapter, and returns what was saved."""
    instrument.sending.set()
    time.sleep(3)
    before = len(read(directory))
    if quiet:
        instrument.sending.clear()
        time.sleep(0.2)
    if kill:
        old = pids("meddesk-adapter-ecg")
        check(len(old) == 1, f"{label}: one adapter to kill")
        for pid in old:
            os.kill(pid, signal.SIGKILL)
    time.sleep(5)
    instrument.sending.set()
    time.sleep(3)
    if kill:
        new = pids("meddesk-adapter-ecg")
        check(len(new) == 1 and new != old, f"{label}: the adapter was replaced")
    return read(directory)[before:]


def marks(rows, signal_id):
    """Each mark as milliseconds since the last good sample before it."""
    result, last = [], None
    for ts, current, absent in rows:
        if current != signal_id:
            continue
        if absent:
            result.append(None if last is None else (ts - last) / 1e6)
        else:
            last = ts
    return result


def expect_one_mark(rows, label, earliest_ms, latest_ms):
    for signal_id, name in ((recording.ECG, "ECG"), (recording.HEART_RATE, "heart rate")):
        found = marks(rows, signal_id)
        shown = ", ".join("?" if m is None else f"{m:.0f}" for m in found) or "none"
        check(len(found) == 1 and found[0] is not None and earliest_ms <= found[0] <= latest_ms,
              f"{label}: one {name} mark {earliest_ms}-{latest_ms} ms after the last sample (marks: {shown})")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--bin", default="build")
    args = parser.parse_args()
    binaries = Path(args.bin).resolve()
    if pids("meddesk-supervisor") or pids("meddesk-recorder"):
        raise SystemExit("MedDesk is running: stop it first")
    work = Path(tempfile.mkdtemp(prefix="meddesk-silent-"))
    (work / "system.conf").write_text(
        f"recorder 25 meddesk-recorder --dir {work} --reader-uid 3999 --state {work}/recording\n"
        f"ecg 30 meddesk-adapter-ecg --device-id 1 --port {PORT} --stale-ms {STALE_MS}\n")
    (work / "recording").touch()      # record from the start, as if the operator had asked
    instrument = Instrument()
    with open(work / "run.log", "w") as log:
        supervisor = subprocess.Popen(
            ["on", "-p", "40", str(binaries / "meddesk-supervisor"), "--config", str(work / "system.conf"),
             "--bin", str(binaries)], cwd=work, stdin=subprocess.DEVNULL, stdout=log, stderr=log)
        try:
            time.sleep(3)
            instrument.start()
            rows = interruption(work, instrument, "instrument quiet", kill=False, quiet=True)
            # The adapter reports this itself, at its limit: the recorder must not add a second mark.
            expect_one_mark(rows, "instrument quiet", STALE_MS, STALE_MS + 300)
            rows = interruption(work, instrument, "quiet and adapter replaced", kill=True, quiet=True)
            # The replacement never saw data, so only the recorder can know that the stream stopped.
            expect_one_mark(rows, "quiet and adapter replaced", STALE_MS + 500, STALE_MS + 900)
            rows = interruption(work, instrument, "adapter replaced, instrument sending", kill=True, quiet=False)
            found = marks(rows, recording.ECG) + marks(rows, recording.HEART_RATE)
            check(not found, "adapter replaced, instrument sending: no mark for a restart shorter than the limit")
        finally:
            instrument.done.set()
            for pid in pids("meddesk-supervisor"):
                os.kill(pid, signal.SIGTERM)
            try:
                supervisor.wait(timeout=15)
            except subprocess.TimeoutExpired:
                supervisor.kill()
    if failures:
        print((work / "run.log").read_text(errors="replace")[-3000:])
        print(f"left for inspection: {work}")
    else:
        shutil.rmtree(work)
    print(f"{failures} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
