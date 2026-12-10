import type { Condition, Signal, SignalName, Snapshot } from "./api";

/** The streams in the prototype scope. `service` is the adapter process that owns each one. */
export const INSTRUMENTS = [
  { id: "ecg", label: "ECG", service: "ecg", signals: ["ecg_waveform", "heart_rate"] },
  { id: "spo2", label: "SpO₂", service: "spo2", signals: ["spo2"] },
  { id: "motion", label: "Motion", service: "accel", signals: ["accel_x", "accel_y", "accel_z"] },
] as const;

export type Instrument = (typeof INSTRUMENTS)[number];
export type InstrumentId = Instrument["id"];

const PROCESS_NAMES: Record<string, string> = {
  recorder: "Recorder",
  usbserial: "USB serial driver",
  ecg: "ECG adapter",
  spo2: "SpO₂ adapter",
  accel: "Motion adapter",
  gateway: "Gateway",
};
export const processName = (name: string) => PROCESS_NAMES[name] ?? name;

export type StreamState = "receiving" | "unavailable" | "no-data";

export const CONDITIONS: Record<Condition, { word: string; tone: "ok" | "bad" | "wait" }> = {
  unknown: { word: "Status unknown", tone: "wait" },
  no_device: { word: "No device", tone: "bad" },
  no_sensor: { word: "No sensor", tone: "bad" },
  standby: { word: "Standby", tone: "wait" },
  bad_signal: { word: "Bad signal", tone: "bad" },
  ok: { word: "OK", tone: "ok" },
  no_cable: { word: "No cable", tone: "bad" },
};

/** What each condition means for each instrument. It is about the equipment, never about a person. */
const HINTS: Record<InstrumentId, Partial<Record<Condition, string>>> = {
  ecg: {
    no_device: "The gateway does not hear the ECG board on USB",
    no_sensor: "The board answers but its ECG chip does not",
    no_cable: "The electrode cable is not plugged into the ECG board",
    standby: "No electrode contact",
    bad_signal: "Electrode contact, but no readable beat",
  },
  spo2: {
    no_device: "The gateway does not hear the SpO₂ board on USB",
    no_sensor: "The board answers but its sensor does not",
    standby: "Ready: no finger, or still acquiring",
    bad_signal: "Signal weak, saturated or out of range. Keep the finger still",
  },
  motion: {
    no_device: "The motion sensor is not connected over Wi-Fi",
    no_sensor: "The board is connected but its accelerometer does not answer",
    standby: "Connected, waiting for data",
  },
};

export function conditionOf(snapshot: Snapshot | null, instrument: Instrument): Condition {
  return snapshot?.states.find((s) => s.name === instrument.service)?.state ?? "unknown";
}

export const hintOf = (condition: Condition, instrument: Instrument) => HINTS[instrument.id][condition];

/** A condition that someone has to act on, unlike standby. */
export const isFault = (condition: Condition) => CONDITIONS[condition].tone === "bad";

export function signalOf(snapshot: Snapshot | null, name: SignalName): Signal | undefined {
  return snapshot?.signals.find((s) => s.signal === name);
}

export function instrumentState(snapshot: Snapshot | null, instrument: Instrument): StreamState {
  const found = instrument.signals.map((name) => signalOf(snapshot, name)).filter((s): s is Signal => !!s);
  if (!found.length) return "no-data";
  return found.every((s) => s.quality !== "unavailable") ? "receiving" : "unavailable";
}

export function sourceOf(snapshot: Snapshot | null, instrument: Instrument) {
  const signal = instrument.signals.map((name) => signalOf(snapshot, name)).find(Boolean);
  return signal ? snapshot?.devices.find((d) => d.id === signal.device) : undefined;
}
