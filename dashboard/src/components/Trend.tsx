import { TREND_MS, type Point } from "../useHistory";

const WIDTH = 240;
const HEIGHT = 36;
/** Points further apart than this are not joined: a gap must look like a gap. */
const GAP_MS = 2500;

export function Trend({ points, label, unit, current }: { points: Point[]; label: string; unit: string; current: boolean }) {
  const values = points.flatMap((p) => (p.v === null ? [] : [p.v]));
  if (values.length < 2) return null;
  const low = Math.min(...values);
  const high = Math.max(...values);
  const floor = low - 1;
  const span = high + 1 - floor;
  const end = points[points.length - 1].t;

  let path = "";
  let last: number | null = null;
  for (const { t, v } of points) {
    if (v === null || end - t > TREND_MS) {
      last = null;
      continue;
    }
    const x = (WIDTH * (1 - (end - t) / TREND_MS)).toFixed(1);
    const y = (HEIGHT - ((v - floor) / span) * HEIGHT).toFixed(1);
    path += last === null || t - last > GAP_MS ? `M${x} ${y}h0` : `L${x} ${y}`;
    last = t;
  }
  // No numbers beside a stream that is not current: a past range must not read as a reading.
  const seen = low.toFixed(0) === high.toFixed(0) ? low.toFixed(0) : `${low.toFixed(0)} to ${high.toFixed(0)}`;
  const range = current ? `, ${seen} ${unit}` : "";

  return (
    <figure className="trend">
      <svg viewBox={`0 -2 ${WIDTH} ${HEIGHT + 4}`} preserveAspectRatio="none" role="img"
        aria-label={`${label} over the last 2 minutes as seen by this browser${range}`}>
        <path d={path} />
      </svg>
      <figcaption className="caption">Last 2 min seen here{range}</figcaption>
    </figure>
  );
}
