/** Gateway API. The session lives in an HttpOnly cookie; only the CSRF value is held in memory. */

export type Role = "viewer" | "operator";
export interface Session { role: Role; csrf: string }

export type Quality = "good" | "degraded" | "unavailable";
export type SignalName = "ecg_waveform" | "heart_rate" | "spo2"
  | "accel_x" | "accel_y" | "accel_z" | "pleth_waveform"
  | "model_baseline" | "model_bicep_curl" | "model_elbow_flexion" | "model_lateral_raise";

export interface Signal { device: number; signal: SignalName; quality: Quality; age_ms: number; value: number | null }
/** Condition of an instrument as its adapter reports it (decision 0010). */
export type Condition = "unknown" | "no_device" | "no_sensor" | "standby" | "bad_signal" | "ok" | "no_cable";

export interface Device { id: number; name: string; simulated: boolean }
export interface Service {
  name: string;
  state: "healthy" | "starting" | "down";
  priority: number;
  restarts: number;
  last_recovery_ms: number | null;
}

export interface LogLine { seq: number; ago_ms: number; text: string }

export interface Curve { reset: boolean; samples: [number, number | null][] }

export interface RecordingFile { id: string; started: number; seconds: number; bytes: number; active: boolean }

export interface Snapshot {
  now_ms: number;
  recorder: { up: false } | { up: true; recording: boolean; saving: boolean; saved: number; dropped: number };
  /** Newest first. The gateway sends it only when it changes; the live hooks keep the last one. */
  recordings?: { total: number; items: RecordingFile[] };
  devices: Device[];
  signals: Signal[];
  states: { device: number; name: string; state: Condition }[];
  supervisor: { up: false } | { up: true; fault_injection: boolean; load_remaining_ms: number };
  services: Service[];
  /** What the supervisor did recently, oldest first. `seq` grows by one per line; it starts again if the supervisor restarts. */
  log?: LogLine[];
  ecg: Curve;
  /** Pulse oximeter curve, relative sensor units. */
  pleth: Curve;
}

export type Fault = { action: "kill" | "freeze"; service: string } | { action: "load"; seconds: number }
  | { action: "network" };

export type RecordingCommand = { action: "start" } | { action: "stop" } | { action: "delete"; id: string };

export class ApiError extends Error {
  constructor(readonly status: number) {
    super(`gateway answered ${status}`);
  }
}

async function request(path: string, init?: RequestInit): Promise<Response> {
  const response = await fetch(path, { credentials: "same-origin", signal: AbortSignal.timeout(5000), ...init });
  if (!response.ok) throw new ApiError(response.status);
  return response;
}

export async function currentSession(): Promise<Session> {
  return (await request("/api/session")).json();
}

/** Web view only: leaves a WebRTC offer for the gateway and returns the id to ask for its answer with. */
export async function requestConnection(session: Session, sdp: string): Promise<string> {
  const response = await request("/api/signal", {
    method: "POST",
    headers: { "Content-Type": "application/json", "X-MedDesk-CSRF": session.csrf },
    body: JSON.stringify({ sdp }),
  });
  return (await response.json()).id;
}

/** Web view only: the gateway's answer, or null while it has not arrived. */
export async function connectionAnswer(id: string): Promise<string | null> {
  return (await (await request(`/api/signal?id=${encodeURIComponent(id)}`)).json()).sdp;
}

export async function signIn(key: string): Promise<Session> {
  const response = await request("/api/session", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ key }),
  });
  return response.json();
}

export async function signOut(session: Session): Promise<void> {
  await request("/api/session", { method: "DELETE", headers: { "X-MedDesk-CSRF": session.csrf } });
}

export async function injectFault(session: Session, fault: Fault): Promise<void> {
  await request("/api/fault", {
    method: "POST",
    headers: { "Content-Type": "application/json", "X-MedDesk-CSRF": session.csrf },
    body: JSON.stringify(fault),
  });
}

/** Gateway page only: operator orders for the recorder. */
export async function recordingCommand(session: Session, command: RecordingCommand): Promise<void> {
  await request("/api/recording", {
    method: "POST",
    headers: { "Content-Type": "application/json", "X-MedDesk-CSRF": session.csrf },
    body: JSON.stringify(command),
  });
}
