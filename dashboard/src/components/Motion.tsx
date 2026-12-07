import { useEffect, useState } from "react";
import type { SignalName, Snapshot } from "../api";
import { signalOf } from "../instruments";
import type { Point } from "../useHistory";

const AXES: [SignalName, string][] = [["accel_x", "X"], ["accel_y", "Y"], ["accel_z", "Z"]];
const RANGE_G = 2;              // bars show -2..2 g, the trace 0..2 g; larger values are drawn at the edge
const WINDOW_MS = 10_000;
const GAP_MS = 500;
const WIDTH = 240;
const HEIGHT = 48;

const clamp = (v: number, low: number, high: number) => Math.min(high, Math.max(low, v));
const signed = (v: number) => `${v < 0 ? "−" : "+"}${Math.abs(v).toFixed(2)}`;

/** Magnitude of the updates this browser received lately. A null point is a visible gap. */
function useMagnitude(magnitude: number | null, snapshot: Snapshot | null): Point[] {
  const [points, setPoints] = useState<Point[]>([]);
  useEffect(() => {
    if (!snapshot) return;
    const now = performance.now();
    setPoints((before) => [...before.filter((p) => now - p.t <= WINDOW_MS), { t: now, v: magnitude }]);
  }, [snapshot, magnitude]);
  return points;
}

function path(points: Point[]): string {
  const end = points.at(-1)?.t ?? 0;
  let d = "";
  let last: number | null = null;
  for (const { t, v } of points) {
    if (v === null) {
      last = null;
      continue;
    }
    const x = (WIDTH * (1 - (end - t) / WINDOW_MS)).toFixed(1);
    const y = (HEIGHT - (clamp(v, 0, RANGE_G) / RANGE_G) * HEIGHT).toFixed(1);
    d += last === null || t - last > GAP_MS ? `M${x} ${y}h0` : `L${x} ${y}`;
    last = t;
  }
  return d;
}

/** Two grid children of a monitor row: the magnitude trace and the per-axis numbers. */
export function Motion({ snapshot }: { snapshot: Snapshot | null }) {
  const values = AXES.map(([name]) => signalOf(snapshot, name)?.value ?? null);
  const magnitude = values.every((v) => v !== null) ? Math.hypot(...(values as number[])) : null;
  const points = useMagnitude(magnitude, snapshot);

  return (
    <>
      <figure className="visual trend magnitude">
        <svg viewBox={`0 -2 ${WIDTH} ${HEIGHT + 4}`} preserveAspectRatio="none" role="img"
          aria-label={magnitude === null ? "Acceleration magnitude: no current data"
            : `Acceleration magnitude, now ${magnitude.toFixed(2)} g`}>
          <line className="rest" x1="0" x2={WIDTH} y1={HEIGHT / 2} y2={HEIGHT / 2} />
          <path d={path(points)} />
        </svg>
        <figcaption className="caption">
          Magnitude, last 10 s seen here · middle line 1 g (gravity){magnitude === null ? "" : ` · now ${magnitude.toFixed(2)} g`}
        </figcaption>
      </figure>
      <div className="numeric">
        <span className="param">Accel <span className="unit">g</span></span>
        <dl className="axes">
          {AXES.map(([name, axis], i) => {
            const v = values[i];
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
