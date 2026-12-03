"""Drives net_recovery.sh from the computer that must be able to reconnect to the target.

    python tests/benchmarks/r2_network.py --ssh <target> preflight    # checks only
    python tests/benchmarks/r2_network.py --ssh <target> rehearse     # REBOOTS the target
    python tests/benchmarks/r2_network.py --ssh <target> run          # kills and restores the network stack

Needs SSH key access, passwordless sudo and the repository copy in ~/meddesk on the target. Have someone
able to switch the target off and on: no software timer covers a hung kernel or a failed shutdown.

The reboot timer on the target is cancelled only after this program has logged in again over a new SSH
connection. If this program or this computer stops, the target reboots by itself.
"""

import argparse
import re
import subprocess
import sys
import time

SCRIPT = "sudo sh meddesk/tests/benchmarks/net_recovery.sh"


def remote(target, command, timeout=40):
    """Returns the output, or None if the target cannot be reached or the command fails."""
    try:
        done = subprocess.run(
            ["ssh", "-o", "ConnectTimeout=5", "-o", "ControlMaster=no", "-o", "ControlPath=none", target,
             f"{SCRIPT} {command}"], capture_output=True, text=True, timeout=timeout)
    except subprocess.TimeoutExpired:
        return None
    if done.returncode != 0:
        print(done.stderr.strip(), file=sys.stderr)
        return None
    return done.stdout.strip()


def boot_of(text):
    found = re.search(r"boot=(.*?)(?: address=|$)", text, re.MULTILINE)
    return found.group(1).strip() if found else None


def wait_for(target, seconds, accept):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        text = remote(target, "status", timeout=15)
        if text and accept(text):
            return text
        time.sleep(5)
    return None


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--ssh", required=True)
    parser.add_argument("action", choices=("preflight", "rehearse", "run"))
    args = parser.parse_args()

    before = remote(args.ssh, "preflight")
    if before is None:
        raise SystemExit("preflight failed: nothing was touched")
    print(before)
    if args.action == "preflight":
        return 0
    run_id = str(int(time.time()))
    old_boot = boot_of(before)
    started = time.monotonic()
    answer = remote(args.ssh, f"{args.action} {run_id}")
    if answer is None:
        raise SystemExit("could not start; if a timer was armed the target will reboot by itself")
    print(answer)

    if args.action == "rehearse":
        after = wait_for(args.ssh, 420, lambda text: boot_of(text) not in (None, old_boot))
        if not after:
            raise SystemExit("the target did NOT come back after the reboot: do not run the real test")
        remote(args.ssh, "rehearsed")
        print(after)
        print(f"rehearsal passed: rebooted and reachable again after {time.monotonic() - started:.0f} s")
        return 0

    time.sleep(25)                  # the stack is being killed; an earlier connection proves nothing
    after = wait_for(args.ssh, 400, lambda text: f"waiting for confirmation of {run_id}" in text
                     or boot_of(text) not in (None, old_boot))
    if not after:
        raise SystemExit("the target cannot be reached: switch it off and on by hand")
    print(after)
    if boot_of(after) != old_boot:
        print("the network was NOT restored in place: the target rebooted (the safety net worked)")
        return 1
    if remote(args.ssh, f"confirm {run_id}") is None:
        raise SystemExit("could not confirm: the target will reboot by itself")
    print(f"network restored without reboot; reachable and confirmed after {time.monotonic() - started:.0f} s")
    return 0


if __name__ == "__main__":
    sys.exit(main())
