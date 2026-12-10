import { useRef } from "react";
import type { SignalName, Snapshot } from "../api";
import { signalOf } from "../instruments";

// The classes of the wearable's movement model (decision 0011), in its own order.
const CLASSES: [SignalName, string][] = [
  ["model_baseline", "Baseline"],
  ["model_bicep_curl", "Bicep curl"],
  ["model_elbow_flexion", "Elbow flexion"],
  ["model_lateral_raise", "Lateral raise"],
];
// Each axis has its own line style, so the three stay apart without relying on colour.
const AXES: { name: SignalName; axis: "x" | "y" | "z"; label: string; dash: string }[] = [
  { name: "accel_x", axis: "x", label: "X", dash: "" },
  { name: "accel_y", axis: "y", label: "Y", dash: "6 4" },
  { name: "accel_z", axis: "z", label: "Z", dash: "1.5 3" },
];
const WINDOW_MS = 6000;         // like the ECG and pulse traces
const RANGE_G = 2;              // the chart shows -2..2 g; larger values are drawn at the edge
const W = 600, H = 100;

interface Point { at: number; x: number | null; y: number | null; z: number | null }

const clamp = (v: number, low: number, high: number) => Math.min(high, Math.max(low, v));
const signed = (v: number) => `${v < 0 ? "−" : "+"}${Math.abs(v).toFixed(2)}`;

/** One line per axis; a missing value breaks the line instead of joining across the gap. */
function path(points: Point[], axis: "x" | "y" | "z", now: number): string {
  let d = "", pen = false;
  for (const p of points) {
    const v = p[axis];
    if (v === null) { pen = false; continue; }
    const x = ((p.at - (now - WINDOW_MS)) / WINDOW_MS) * W;
    const y = H / 2 - (clamp(v, -RANGE_G, RANGE_G) / RANGE_G) * (H / 2 - 2);
    d += `${pen ? "L" : "M"}${x.toFixed(1)} ${y.toFixed(1)}`;
    pen = true;
  }
  return d;
}

/**
 * Two grid children of a monitor row: the acceleration on X, Y and Z over the last seconds this browser
 * received, and the class the movement model on the sensor rates highest.
 */
export function Motion({ snapshot }: { snapshot: Snapshot | null }) {
  const value = (name: SignalName) => signalOf(snapshot, name)?.value ?? null;
  const points = useRef<Point[]>([]);
  const seen = useRef<Snapshot | null>(null);

  const now = Date.now();
  if (snapshot !== seen.current) {          // one point per update from the gateway
    seen.current = snapshot;
    points.current.push({ at: now, x: value("accel_x"), y: value("accel_y"), z: value("accel_z") });
  }
  points.current = points.current.filter((p) => p.at > now - WINDOW_MS);
  const current = AXES.some((a) => value(a.name) !== null);

  const scored = CLASSES.map(([name, label]) => ({ label, v: value(name) })).filter((c) => c.v !== null);
  const top = scored.length ? scored.reduce((a, b) => (b.v! > a.v! ? b : a)) : null;

  return (
    <>
      <figure className="visual">
        <div className="trace" data-current={current}>
          <svg className="waveform motion-chart" viewBox={`0 0 ${W} ${H}`} preserveAspectRatio="none" role="img"
            aria-label={`Acceleration on X, Y and Z, last 6 seconds: ${current ? "receiving" : "not current"}`}>
            <line className="zero" x1="0" x2={W} y1={H / 2} y2={H / 2} />
            {AXES.map((a) => (
              <path key={a.axis} d={path(points.current, a.axis, now)} strokeDasharray={a.dash || undefined} />
            ))}
          </svg>
          {!current && <div className="veil">No current data</div>}
        </div>
        <figcaption className="caption">Acceleration in g, last 6 s · from −2 to +2 g, 0 in the middle</figcaption>
        <dl className="axes">
          {AXES.map((a) => {
            const v = value(a.name);
            return (
              <div key={a.axis}>
                <dt>
                  <svg viewBox="0 0 24 8" aria-hidden="true"><line x1="0" x2="24" y1="4" y2="4" strokeDasharray={a.dash || undefined} /></svg>
                  {a.label}
                </dt>
                <dd>{v === null ? "—" : signed(v)}</dd>
              </div>
            );
          })}
        </dl>
      </figure>
      <div className="numeric">
        <span className="param">Movement</span>
        <div className="reading" data-empty={!top}>
          <span className="result">{top ? top.label : "—"}</span>
        </div>
        <p className="caption">
          {top ? `Model output ${Math.round(top.v!)}% · from the model on the sensor, every 2 s` : "No model output"}
        </p>
      </div>
    </>
  );
}
