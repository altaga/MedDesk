"""Exports MedDesk recordings (.mdr) as a FHIR R4 Bundle of Device and Observation resources.

    python scripts/export_fhir.py md-*.mdr -o export.json [--interval 1.0] [--no-waveform]

Scope and limits:
  * For interoperability experiments. One export of simulator data passed the HL7 validator against
    FHIR 4.0.1 and its vital signs profiles with no errors (docs/interoperability.md). That does not
    certify anything. There is no patient: the subject only says so.
  * Observations are "preliminary": nobody has verified the readings.
  * Numeric signals are reduced to the last value of each interval. Interruptions are kept, as
    observations with dataAbsentReason.
  * Dates come from the gateway's wall clock (clock anchor records); they are only as good as it.
  * The waveform sample period is estimated from the arrival times at the gateway. When samples arrive
    in a burst, for example after a reconnection, the estimate is shorter than the instrument's period
    (up to 2.6 % seen on a 250 Hz stream). The recording does not carry the nominal rate.
  * Data from instruments that declared themselves simulated is tagged HTEST (test health data).
"""

from __future__ import annotations

import argparse
import json
import struct
import sys
import uuid
import zlib
from datetime import datetime, timezone

MAGIC = b"MDR1"
REC_MEASUREMENT, REC_DEVICE, REC_CLOCK = 1, 2, 3
MEASUREMENT = struct.Struct("<QIIdII")      # timestamp, device, signal, value, quality, reserved
DEVICE = struct.Struct("<II16s")
CLOCK = struct.Struct("<QQ")
MAX_PAYLOAD = 64

ECG, HEART_RATE, SPO2, SYSTOLIC, DIASTOLIC = 1, 2, 3, 4, 5
UNAVAILABLE = 2
WAVE_GAP_NS = 100_000_000
WAVE_CHUNK_NS = 10_000_000_000

LOINC = "http://loinc.org"
UCUM = "http://unitsofmeasure.org"
NUMERIC = {
    HEART_RATE: ("8867-4", "Heart rate", "beats/minute", "/min"),
    SPO2: ("59408-5", "Oxygen saturation in Arterial blood by Pulse oximetry", "%", "%"),
}
PRESSURE = {SYSTOLIC: ("8480-6", "Systolic blood pressure"), DIASTOLIC: ("8462-4", "Diastolic blood pressure")}


class Damaged(Exception):
    pass


def read_records(path):
    """Yields (type, payload). Raises Damaged at the first record that fails its checksum."""
    with open(path, "rb") as handle:
        if handle.read(4) != MAGIC:
            raise Damaged(f"{path}: not a MedDesk recording")
        while True:
            head = handle.read(4)
            if not head:
                return
            if len(head) != 4:
                raise Damaged(f"{path}: torn record")
            kind, length = struct.unpack("<HH", head)
            if length > MAX_PAYLOAD:
                raise Damaged(f"{path}: impossible record length")
            body = handle.read(length + 4)
            if len(body) != length + 4:
                raise Damaged(f"{path}: torn record")
            payload, crc = body[:length], struct.unpack("<I", body[length:])[0]
            if zlib.crc32(head + payload) != crc:
                raise Damaged(f"{path}: checksum mismatch")
            yield kind, payload


def load(path):
    devices, measurements, anchor, damage = {}, [], None, None
    try:
        for kind, payload in read_records(path):
            if kind == REC_DEVICE and len(payload) == DEVICE.size:
                device_id, simulated, name = DEVICE.unpack(payload)
                devices[device_id] = (name.split(b"\0")[0].decode("ascii", "replace"), bool(simulated))
            elif kind == REC_MEASUREMENT and len(payload) == MEASUREMENT.size:
                ts, device_id, signal, value, quality, _ = MEASUREMENT.unpack(payload)
                measurements.append((ts, device_id, signal, value, quality))
            elif kind == REC_CLOCK and len(payload) == CLOCK.size and anchor is None:
                monotonic, unix = CLOCK.unpack(payload)
                anchor = unix - monotonic
    except Damaged as error:
        damage = str(error)
    return devices, measurements, anchor, damage


def identifier(*parts):
    return "urn:uuid:" + str(uuid.uuid5(uuid.NAMESPACE_URL, "meddesk/" + "/".join(map(str, parts))))


def instant(ns):
    return datetime.fromtimestamp(ns / 1e9, tz=timezone.utc).isoformat(timespec="milliseconds").replace("+00:00", "Z")


class Export:
    def __init__(self, source, devices, offset):
        self.source, self.devices, self.offset = source, devices, offset
        self.entries, self.known = [], set()

    def add(self, key, resource):
        self.entries.append({"fullUrl": identifier(self.source, *key), "resource": resource})

    def meta(self, device_id):
        if not self.devices.get(device_id, ("", False))[1]:
            return {}
        return {"meta": {"tag": [{"system": "http://terminology.hl7.org/CodeSystem/v3-ActReason", "code": "HTEST",
                                  "display": "test health data"}]}}

    def device(self, device_id):
        reference = identifier(self.source, "device", device_id)
        if device_id not in self.known:
            self.known.add(device_id)
            name, simulated = self.devices.get(device_id, (f"device {device_id}", False))
            resource = {"resourceType": "Device", **self.meta(device_id),
                        "deviceName": [{"name": name, "type": "user-friendly-name"}]}
            if simulated:
                resource["note"] = [{"text": "The instrument protocol declared this source as simulated."}]
            self.add(("device", device_id), resource)
        return {"reference": reference}

    def observation(self, key, device_id, code, **fields):
        # The FHIR vital signs profiles require a subject. The gateway has no patients, so the reference
        # carries only that statement: no identity is made up.
        device = self.device(device_id)
        self.add(key, {"resourceType": "Observation", **self.meta(device_id), "status": "preliminary",
                       "category": [{"coding": [{"system": "http://terminology.hl7.org/CodeSystem/observation-category",
                                                 "code": "vital-signs"}]}],
                       "code": code, "subject": NO_SUBJECT, "device": device, **fields})


def coded(code, display):
    return {"coding": [{"system": LOINC, "code": code, "display": display}]}


def quantity(value, unit, ucum):
    return {"value": round(value, 3), "unit": unit, "system": UCUM, "code": ucum}


NO_SUBJECT = {"display": "No patient: the gateway does not register patients"}
ABSENT = {"coding": [{"system": "http://terminology.hl7.org/CodeSystem/data-absent-reason", "code": "unknown"}],
          "text": "Stream unavailable"}


def numeric_code(signal):
    code, display = NUMERIC[signal][:2]
    result = coded(code, display)
    if signal == SPO2:      # the FHIR oxygen saturation profile also requires the general code
        result["coding"].insert(0, {"system": LOINC, "code": "2708-6",
                                    "display": "Oxygen saturation in Arterial blood"})
    return result


def numeric(export, measurements, interval_ns):
    buckets, marks = {}, []
    for ts, device_id, signal, value, quality in measurements:
        if signal not in NUMERIC:
            continue
        if quality == UNAVAILABLE:
            marks.append((ts, device_id, signal))
        else:
            buckets[(device_id, signal, ts // interval_ns)] = (ts, value)
    for (device_id, signal, _), (ts, value) in sorted(buckets.items(), key=lambda item: item[1][0]):
        unit, ucum = NUMERIC[signal][2:]
        export.observation(("obs", signal, device_id, ts), device_id, numeric_code(signal),
                           effectiveDateTime=instant(ts + export.offset), valueQuantity=quantity(value, unit, ucum))
    for ts, device_id, signal in marks:
        export.observation(("absent", signal, device_id, ts), device_id, numeric_code(signal),
                           effectiveDateTime=instant(ts + export.offset), dataAbsentReason=ABSENT)


def pressure(export, measurements):
    readings = {}
    for ts, device_id, signal, value, quality in measurements:
        if signal in PRESSURE:
            readings.setdefault((ts, device_id), {})[signal] = None if quality == UNAVAILABLE else value
    for (ts, device_id), parts in sorted(readings.items()):
        components = []
        for signal, value in sorted(parts.items()):
            component = {"code": coded(*PRESSURE[signal])}
            if value is None:
                component["dataAbsentReason"] = ABSENT
            else:
                component["valueQuantity"] = quantity(value, "mm[Hg]", "mm[Hg]")
            components.append(component)
        export.observation(("bp", device_id, ts), device_id, coded("85354-9", "Blood pressure panel with all children optional"),
                           effectiveDateTime=instant(ts + export.offset), component=components)


def waveform(export, measurements):
    segments = {}
    open_segment = {}
    for ts, device_id, signal, value, quality in measurements:
        if signal != ECG:
            continue
        if quality == UNAVAILABLE:
            open_segment.pop(device_id, None)
            continue
        current = open_segment.get(device_id)
        if current is None or ts - current[-1][0] > WAVE_GAP_NS or ts - current[0][0] >= WAVE_CHUNK_NS:
            current = open_segment[device_id] = []
            segments.setdefault(device_id, []).append(current)
        current.append((ts, value))
    for device_id, parts in segments.items():
        for samples in parts:
            if len(samples) < 2 or samples[-1][0] == samples[0][0]:
                continue
            first, last = samples[0][0], samples[-1][0]
            export.observation(
                ("wave", device_id, first), device_id, {"text": "ECG waveform"},
                effectivePeriod={"start": instant(first + export.offset), "end": instant(last + export.offset)},
                valueSampledData={
                    "origin": {"value": 0, "unit": "mV", "system": UCUM, "code": "mV"},
                    "period": round((last - first) / (len(samples) - 1) / 1e6, 4),
                    "dimensions": 1,
                    "data": " ".join(f"{value:.4g}" for _, value in samples),
                })


def export_bundle(paths, interval=1.0, include_waveform=True):
    entries, problems = [], []
    for path in paths:
        devices, measurements, offset, damage = load(path)
        if damage:
            problems.append(damage)
        if not measurements:
            continue
        if offset is None:
            problems.append(f"{path}: no clock anchor, cannot date its measurements; skipped")
            continue
        export = Export(path.replace("\\", "/").rsplit("/", 1)[-1], devices, offset)
        numeric(export, measurements, max(1, int(interval * 1e9)))
        pressure(export, measurements)
        if include_waveform:
            waveform(export, measurements)
        entries.extend(export.entries)
    return {"resourceType": "Bundle", "type": "collection", "entry": entries}, problems


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("recordings", nargs="+")
    parser.add_argument("-o", "--output", required=True)
    parser.add_argument("--interval", type=float, default=1.0, help="seconds per heart rate and SpO2 observation")
    parser.add_argument("--no-waveform", action="store_true")
    args = parser.parse_args(argv)
    if args.interval <= 0:
        parser.error("--interval must be positive")
    bundle, problems = export_bundle(args.recordings, args.interval, not args.no_waveform)
    with open(args.output, "w", encoding="utf-8") as handle:
        json.dump(bundle, handle, separators=(",", ":"), allow_nan=False)
    for problem in problems:
        print(problem, file=sys.stderr)
    print(f"{args.output}: {len(bundle['entry'])} resources")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
