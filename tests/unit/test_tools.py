"""Tests of the recording exporter and the dataset replay. Pure Python, runs on any host:

    python -m unittest discover -s tests/unit

All data here is written by the tests themselves.
"""

import json
import struct
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "scripts"), str(ROOT / "simulators")]

import export_fhir  # noqa: E402
from meddesk_sim import replay  # noqa: E402

SECOND = 1_000_000_000
EPOCH = 1_796_000_000 * SECOND


def record(kind, payload):
    head = struct.pack("<HH", kind, len(payload))
    return head + payload + struct.pack("<I", zlib.crc32(head + payload))


def clock():
    return record(3, export_fhir.CLOCK.pack(10 * SECOND, EPOCH))


def device(simulated=1):
    return record(2, export_fhir.DEVICE.pack(1, simulated, b"ecg"))


def sample(offset_ns, signal, value, quality=0):
    return record(1, export_fhir.MEASUREMENT.pack(10 * SECOND + offset_ns, 1, signal, value, quality, 0))


class Export(unittest.TestCase):
    def export(self, body, **options):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "a.mdr"
            path.write_bytes(b"MDR1" + body)
            bundle, problems = export_fhir.export_bundle([str(path)], **options)
        json.dumps(bundle, allow_nan=False)
        observations = [e["resource"] for e in bundle["entry"] if e["resource"]["resourceType"] == "Observation"]
        return bundle, observations, problems

    def test_numeric_is_reduced_per_interval_and_dated_from_the_clock_anchor(self):
        body = clock() + device() + sample(0, 2, 70) + sample(500_000_000, 2, 71) + sample(1_200_000_000, 2, 72)
        _, observations, problems = self.export(body)
        self.assertEqual([], problems)
        self.assertEqual([71, 72], [o["valueQuantity"]["value"] for o in observations])
        self.assertEqual("8867-4", observations[0]["code"]["coding"][0]["code"])
        self.assertEqual(export_fhir.instant(EPOCH + 500_000_000), observations[0]["effectiveDateTime"])
        self.assertEqual(["display"], list(observations[0]["subject"]))    # no patient is made up

    def test_oxygen_saturation_carries_the_code_its_profile_requires(self):
        _, observations, _ = self.export(clock() + device() + sample(0, 3, 97.0))
        self.assertEqual(["2708-6", "59408-5"], [c["code"] for c in observations[0]["code"]["coding"]])

    def test_unavailable_has_no_value(self):
        _, observations, _ = self.export(clock() + device() + sample(0, 3, 0.0, quality=2))
        self.assertNotIn("valueQuantity", observations[0])
        self.assertIn("dataAbsentReason", observations[0])

    def test_simulated_sources_are_tagged_and_others_are_not(self):
        for flag, expected in ((1, True), (0, False)):
            _, observations, _ = self.export(clock() + device(flag) + sample(0, 3, 97.0))
            self.assertEqual(expected, "meta" in observations[0])

    def test_pressure_is_one_panel_with_two_components(self):
        _, observations, _ = self.export(clock() + device() + sample(0, 4, 118) + sample(0, 5, 76))
        self.assertEqual(1, len(observations))
        self.assertEqual([118, 76], [c["valueQuantity"]["value"] for c in observations[0]["component"]])

    def test_waveform_splits_at_gaps(self):
        body = clock() + device() + b"".join(sample(i * 4_000_000, 1, i / 100) for i in range(5))
        body += b"".join(sample(SECOND + i * 4_000_000, 1, 0.0) for i in range(3))
        _, observations, _ = self.export(body)
        waves = [o for o in observations if "valueSampledData" in o]
        self.assertEqual(2, len(waves))
        self.assertAlmostEqual(4.0, waves[0]["valueSampledData"]["period"])
        self.assertEqual(5, len(waves[0]["valueSampledData"]["data"].split()))

    def test_damage_is_reported_and_only_intact_records_are_used(self):
        good = clock() + device() + sample(0, 3, 97.0)
        bad = bytearray(sample(SECOND, 3, 50.0))
        bad[10] ^= 0xFF
        _, observations, problems = self.export(good + bytes(bad))
        self.assertEqual(1, len(observations))
        self.assertIn("checksum", problems[0])

    def test_without_a_clock_anchor_nothing_is_invented(self):
        bundle, _, problems = self.export(device() + sample(0, 3, 97.0))
        self.assertEqual([], bundle["entry"])
        self.assertIn("no clock anchor", problems[0])


class Replay(unittest.TestCase):
    def files(self, directory, signals, numerics):
        a, b = Path(directory) / "s.csv", Path(directory) / "n.csv"
        a.write_text(signals, encoding="utf-8")
        b.write_text(numerics, encoding="utf-8")
        return str(a), str(b)

    def test_missing_values_become_silence(self):
        with tempfile.TemporaryDirectory() as directory:
            paths = self.files(directory, "Time [s], II\n0,0.1\n0.008,NaN\n0.016,0.3\n",
                               "Time [s], HR, SpO2\n0,80,97\n1,NaN,NaN\n")
            (ecg_period, ecg), (spo2_period, spo2) = replay.plan(*paths)
        self.assertAlmostEqual(0.008, ecg_period)
        self.assertAlmostEqual(1.0, spo2_period)
        self.assertEqual(["0.1000 80.0", None, "0.3000 80.0"], ecg)
        self.assertEqual(["97.0", None], spo2)

    def test_rounded_signal_times_are_accepted_and_real_gaps_are_not(self):
        with tempfile.TemporaryDirectory() as directory:
            rows = "".join(f"{100 + i * 0.008:.2f},0.1\n" for i in range(20))      # some times repeat
            paths = self.files(directory, "Time [s], II\n" + rows, "Time [s], HR, SpO2\n100,80,97\n101,80,97\n")
            (period, ecg), _ = replay.plan(*paths)
            self.assertAlmostEqual(0.008, period, places=3)
            self.assertEqual(20, len(ecg))
            paths = self.files(directory, "Time [s], II\n0,1\n0.008,1\n5,1\n5.008,1\n",
                               "Time [s], HR, SpO2\n0,1,1\n1,1,1\n")
            with self.assertRaisesRegex(ValueError, "not evenly spaced"):
                replay.plan(*paths)

    def test_unknown_layout_is_refused_with_the_columns_found(self):
        with tempfile.TemporaryDirectory() as directory:
            paths = self.files(directory, "Time [s], V\n0,1\n1,1\n", "Time [s], HR, SpO2\n0,1,1\n1,1,1\n")
            with self.assertRaisesRegex(ValueError, "missing column"):
                replay.plan(*paths)


if __name__ == "__main__":
    unittest.main()
