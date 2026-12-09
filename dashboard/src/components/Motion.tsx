import type { SignalName, Snapshot } from "../api";
import { signalOf } from "../instruments";

// The classes of the wearable's movement model (decision 0011), in its own order.
const CLASSES: [SignalName, string][] = [
  ["model_baseline", "Baseline"],
  ["model_bicep_curl", "Bicep curl"],
  ["model_elbow_flexion", "Elbow flexion"],
  ["model_lateral_raise", "Lateral raise"],
];
const AXES: [SignalName, string][] = [["accel_x", "X"], ["accel_y", "Y"], ["accel_z", "Z"]];
const RANGE_G = 2;              // axis bars show -2..2 g; larger values are drawn at the edge

const clamp = (v: number, low: number, high: number) => Math.min(high, Math.max(low, v));
const signed = (v: number) => `${v < 0 ? "−" : "+"}${Math.abs(v).toFixed(2)}`;

/** Two grid children of a monitor row: the model's output per class, and the three axes. */
export function Motion({ snapshot }: { snapshot: Snapshot | null }) {
  const value = (name: SignalName) => signalOf(snapshot, name)?.value ?? null;

  return (
    <>
      <figure className="visual">
        <dl className="classes">
          {CLASSES.map(([name, label]) => {
            const v = value(name);
            return (
              <div key={name}>
                <dt>{label}</dt>
                <dd aria-hidden="true">
                  <svg viewBox="0 0 100 12" preserveAspectRatio="none">
                    <rect x="0" y="2" width={v === null ? 0 : clamp(v, 0, 100)} height="8" />
                    <line x1="0" x2="0" y1="0" y2="12" />
                  </svg>
                </dd>
                <dd>{v === null ? "—" : `${Math.round(v)}%`}</dd>
              </div>
            );
          })}
        </dl>
        <figcaption className="caption">Raw output of the movement model on the sensor, every 2 s</figcaption>
      </figure>
      <div className="numeric">
        <span className="param">Accel <span className="unit">g</span></span>
        <dl className="axes">
          {AXES.map(([name, axis]) => {
            const v = value(name);
            const length = v === null ? 0 : (clamp(v, -RANGE_G, RANGE_G) / RANGE_G) * 100;
            return (
              <div key={name}>
                <dt>{axis}</dt>
                <dd>{v === null ? "—" : signed(v)}</dd>
                <dd aria-hidden="true">
                  <svg viewBox="0 0 200 12" preserveAspectRatio="none">
                    <rect x={100 + Math.min(0, length)} y="2" width={Math.abs(length)} height="8" />
                    <line x1="100" x2="100" y1="0" y2="12" />
                  </svg>
                </dd>
              </div>
            );
          })}
        </dl>
      </div>
    </>
  );
}
