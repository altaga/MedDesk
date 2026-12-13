"""Replays a recorded dataset through the prototype instrument protocol. Development only.

    python -m meddesk_sim.replay --host <gateway> --signals bidmc_01_Signals.csv --numerics bidmc_01_Numerics.csv

Expects the CSV layout of the PhysioNet BIDMC PPG and Respiration dataset: a "Time [s]" column, ECG lead
"II" in the signals file, and "HR" and "SpO2" in the numerics file. The dataset is not part of this
repository; download it yourself and follow its license and citation terms (docs/protocols.md).

Replayed data is not a live instrument, so the stream declares itself simulated.
"""

from __future__ import annotations

import argparse
import bisect
import csv
import math
import threading
import time

from .__main__ import tcp_stream


ROUNDING = 0.02             # seconds a printed time may be away from its place on an even grid


def read_columns(path, wanted, even=False):
    """Returns the time column and the wanted columns; missing or non-numeric cells become None.

    With even=True the samples must be evenly spaced, and the returned times are that grid: files such as
    BIDMC print times with few digits, so that consecutive samples can show the same time.
    """
    with open(path, newline="", encoding="utf-8-sig") as handle:
        rows = csv.reader(handle)
        header = [name.strip() for name in next(rows)]
        missing = [name for name in ["Time [s]", *wanted] if name not in header]
        if missing:
            raise ValueError(f"{path}: missing column(s) {missing}; found {header}")
        indexes = [header.index(name) for name in ["Time [s]", *wanted]]
        columns = [[] for _ in indexes]
        for row in rows:
            if not row:
                continue
            for column, index in zip(columns, indexes):
                try:
                    value = float(row[index])
                except (ValueError, IndexError):
                    value = None
                column.append(value if value is not None and math.isfinite(value) else None)
    times = columns[0]
    if len(times) < 2 or any(t is None for t in times) or times[-1] <= times[0]:
        raise ValueError(f"{path}: the time column must be complete and increasing")
    if even:
        step = (times[-1] - times[0]) / (len(times) - 1)
        grid = [times[0] + i * step for i in range(len(times))]
        if any(abs(t - g) > ROUNDING for t, g in zip(times, grid)):
            raise ValueError(f"{path}: samples are not evenly spaced")
        times = grid
    elif any(b <= a for a, b in zip(times, times[1:])):
        raise ValueError(f"{path}: the time column must be complete and increasing")
    return times, columns[1:]


def latest(times, values, t):
    index = bisect.bisect_right(times, t) - 1
    return values[index] if index >= 0 else None


def plan(signals_path, numerics_path):
    """Builds the two streams: (period, [message or None]). None means the source has no value then."""
    times, (lead,) = read_columns(signals_path, ["II"], even=True)
    numeric_times, (rate, saturation) = read_columns(numerics_path, ["HR", "SpO2"])
    ecg = []
    for t, millivolts in zip(times, lead):
        bpm = latest(numeric_times, rate, t)
        ecg.append(None if millivolts is None or bpm is None else f"{millivolts:.4f} {bpm:.1f}")
    spo2 = [None if value is None else f"{value:.1f}" for value in saturation]
    period = (times[-1] - times[0]) / (len(times) - 1)
    numeric_period = (numeric_times[-1] - numeric_times[0]) / (len(numeric_times) - 1)
    return (period, ecg), (numeric_period, spo2)


def stream(name, keyword, host, port, period, values, stop):
    """Sends the values in a loop. A gap in the source is silence on the wire, never a repeated value."""
    def line(seq, _):
        value = values[seq % len(values)]
        return None if value is None else f"{keyword} {seq} {value}"
    tcp_stream(name, host, port, period, line, stop, None)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--host", required=True)
    parser.add_argument("--signals", required=True)
    parser.add_argument("--numerics", required=True)
    parser.add_argument("--duration", type=float, default=60.0)
    args = parser.parse_args(argv)
    (ecg_period, ecg), (spo2_period, spo2) = plan(args.signals, args.numerics)
    stop = threading.Event()
    threads = [
        threading.Thread(target=stream, args=("ecg", "ECG", args.host, 5001, ecg_period, ecg, stop)),
        threading.Thread(target=stream, args=("spo2", "SPO2", args.host, 5002, spo2_period, spo2, stop)),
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
