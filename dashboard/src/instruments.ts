import type { Signal, SignalName, Snapshot } from "./api";

/** The streams in the prototype scope. `service` is the adapter process that owns each one. */
export const INSTRUMENTS = [
  { id: "ecg", label: "ECG", service: "ecg", signals: ["ecg_waveform", "heart_rate"] },
  { id: "spo2", label: "SpO₂", service: "spo2", signals: ["spo2"] },
  { id: "nibp", label: "Blood pressure", service: "bp", signals: ["nibp_systolic", "nibp_diastolic"] },
  { id: "motion", label: "Motion", service: "accel", signals: ["accel_x", "accel_y", "accel_z"] },
] as const;

export type Instrument = (typeof INSTRUMENTS)[number];
export type InstrumentId = Instrument["id"];

const PROCESS_NAMES: Record<string, string> = {
  recorder: "Recorder",
  ecg: "ECG adapter",
  spo2: "SpO₂ adapter",
  bp: "Blood pressure adapter",
  accel: "Motion adapter",
  gateway: "Gateway",
};
export const processName = (name: string) => PROCESS_NAMES[name] ?? name;

export type StreamState = "receiving" | "unavailable" | "no-data";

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
