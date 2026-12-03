"""Development-only simulators for the three prototype instruments. Not a medical device.

Signals are synthetic. Every connection and datagram declares itself as simulated.

    python -m meddesk_sim --host <gateway address> --duration 60
"""

from __future__ import annotations

import argparse
import math
import random
import socket
import threading
import time


def ecg_sample(t: float, bpm: float) -> float:
    """Synthetic ECG-like waveform in millivolts: P, QRS and T as Gaussian bumps."""
    phase = (t * bpm / 60.0) % 1.0
    bumps = ((0.18, 0.025, 0.12), (0.37, 0.010, -0.10), (0.40, 0.012, 1.05),
             (0.43, 0.010, -0.22), (0.68, 0.050, 0.28))
    value = sum(a * math.exp(-(((phase - c) / w) ** 2)) for c, w, a in bumps)
    return value + random.gauss(0.0, 0.012)


def paced(period: float, stop: threading.Event):
    """Yields (sequence, elapsed seconds) at a fixed rate without accumulating drift."""
    start = time.monotonic()
    seq = 0
    while not stop.is_set():
        delay = start + seq * period - time.monotonic()
        if delay > 0 and stop.wait(delay):
            return
        yield seq, time.monotonic() - start
        seq += 1


def tcp_stream(name, host, port, period, line, stop, pause):
    """Sends one TCP stream, reconnecting whenever the gateway side restarts."""
    sent = failed = 0
    sock = None
    for seq, t in paced(period, stop):
        if pause and pause[0] <= t < pause[1]:
            continue  # the instrument goes quiet without closing the link
        message = line(seq, t)
        if message is None:
            continue  # the source has no value for this instant
        try:
            if sock is None:
                sock = socket.create_connection((host, port), timeout=1.0)
                sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                sock.sendall(f"HELLO MDSIM1 {name} simulated=1\n".encode())
            sock.sendall((message + "\n").encode())
            sent += 1
        except OSError:
            failed += 1
            if sock is not None:
                sock.close()
            sock = None
            stop.wait(0.05)
    if sock is not None:
        sock.close()
    print(f"{name}: sent {sent} messages")
    if failed:
        print(f"{name}: {failed} messages could not be sent (no connection)")


def udp_stream(host, port, period, stop):
    sent = failed = 0
    last = None
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        for seq, _ in paced(period, stop):
            systolic = 118 + random.gauss(0, 3)
            diastolic = 76 + random.gauss(0, 2)
            try:
                sock.sendto(f"MDSIM1 BP simulated=1 {seq} {systolic:.0f} {diastolic:.0f}\n".encode(), (host, port))
                sent += 1
            except OSError as error:  # this computer's network refused it: say so and keep sending
                failed += 1
                last = error
    print(f"bp: sent {sent} datagrams")
    if failed:
        print(f"bp: {failed} datagrams could not be sent: {last}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--host", required=True)
    parser.add_argument("--duration", type=float, default=60.0, help="seconds")
    parser.add_argument("--bp-period", type=float, default=5.0, help="seconds between blood pressure readings")
    parser.add_argument("--ecg-pause", type=float, nargs=2, metavar=("FROM", "TO"),
                        help="silence the ECG instrument between these seconds")
    args = parser.parse_args()

    stop = threading.Event()
    threads = [
        threading.Thread(target=tcp_stream, args=(
            "ecg", args.host, 5001, 1 / 250,
            lambda s, t: f"ECG {s} {ecg_sample(t, 72):.4f} {72 + random.gauss(0, 0.6):.1f}",
            stop, args.ecg_pause)),
        threading.Thread(target=tcp_stream, args=(
            "spo2", args.host, 5002, 1.0,
            lambda s, t: f"SPO2 {s} {min(100.0, 97.2 + random.gauss(0, 0.4)):.1f}",
            stop, None)),
        threading.Thread(target=udp_stream, args=(args.host, 5003, args.bp_period, stop)),
    ]
    for thread in threads:
        thread.start()
    try:
        time.sleep(args.duration)
    except KeyboardInterrupt:
        pass
    stop.set()
    for thread in threads:
        thread.join()


if __name__ == "__main__":
    main()
