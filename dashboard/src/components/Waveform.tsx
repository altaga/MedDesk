import { useEffect, useRef } from "react";
import { CLOUD } from "../config";
import { WINDOW_MS, type WaveStore } from "../waveStore";

/**
 * `ecg` is in millivolts and carries a scale bar (1, 0.5, 0.25 or 0.1 mV). `pleth` has no unit: it fills the height with what the
 * sensor sent. Samples further apart than `gapMs` are not joined: a gap must look like a gap.
 */
const CURVES = {
  // At least 0.5 mV high (-0.125 to 0.375 mV): the dry electrodes give small beats. A larger beat widens it.
  ecg: { gapMs: 60, low: -0.125, high: 0.375, minSpan: 0, millivolts: true },
  pleth: { gapMs: 200, low: Infinity, high: -Infinity, minSpan: 20, millivolts: false },
};
/** The trace runs slightly behind so that batches arrive before they are due on screen. */
const DELAY_MS = CLOUD ? 400 : 150;
/** How far the trace keeps scrolling while no new batch arrives. */
const COAST_MS = CLOUD ? 1000 : 500;

export function Waveform({ store, label, curve }: { store: WaveStore; label: string; curve: keyof typeof CURVES }) {
  const ref = useRef<HTMLCanvasElement>(null);

  useEffect(() => {
    const canvas = ref.current!;
    const context = canvas.getContext("2d")!;
    const shape = CURVES[curve];
    const reduced = window.matchMedia("(prefers-reduced-motion: reduce)");
    let frame = 0;
    let timer = 0;

    const draw = () => {
      const ratio = window.devicePixelRatio || 1;
      const width = canvas.clientWidth;
      const height = canvas.clientHeight;
      if (canvas.width !== Math.round(width * ratio) || canvas.height !== Math.round(height * ratio)) {
        canvas.width = Math.round(width * ratio);
        canvas.height = Math.round(height * ratio);
      }
      context.setTransform(ratio, 0, 0, ratio, 0, 0);
      context.clearRect(0, 0, width, height);
      const style = getComputedStyle(canvas);

      context.strokeStyle = style.borderTopColor;
      context.lineWidth = 1;
      context.beginPath();
      for (let second = 1; second < WINDOW_MS / 1000; second++) {
        const x = Math.round((width * second * 1000) / WINDOW_MS) + 0.5;
        context.moveTo(x, 0);
        context.lineTo(x, height);
      }
      context.stroke();

      let { low, high } = shape;
      let drawn = false;
      for (const [, v] of store.samples) {
        if (v === null) continue;
        drawn = true;
        low = Math.min(low, v);
        high = Math.max(high, v);
      }
      if (low > high) low = high = 0;
      if (high - low < shape.minSpan) {
        const middle = (high + low) / 2;
        low = middle - shape.minSpan / 2;
        high = middle + shape.minSpan / 2;
      }
      const scale = (height - 12) / (high - low);
      if (shape.millivolts && drawn) {          // no scale beside an empty trace
        // A scale bar: the vertical scale follows the data, so its size has to be on screen. The largest
        // round value that fits.
        const mv = [1, 0.5, 0.25, 0.1].find((m) => m * scale <= height - 16) ?? 0.1;
        context.strokeStyle = style.color;
        context.fillStyle = style.color;
        context.lineWidth = 2;
        context.beginPath();
        context.moveTo(5, 8);
        context.lineTo(5, 8 + mv * scale);
        context.stroke();
        context.font = "12px system-ui, sans-serif";
        context.textBaseline = "middle";
        context.fillText(`${mv} mV`, 11, 8 + (mv * scale) / 2);
      }
      const elapsed = reduced.matches ? 0 : Math.min(performance.now() - store.receivedAt, COAST_MS) - DELAY_MS;
      const end = store.serverNow + elapsed;
      context.strokeStyle = style.color;
      context.lineWidth = 1.6;
      context.lineJoin = "round";
      context.beginPath();
      let last: number | null = null;
      for (const [t, v] of store.samples) {
        if (t > end) break;
        if (v === null) {
          last = null;
          continue;
        }
        const x = width * (1 - (end - t) / WINDOW_MS);
        const y = height - 6 - ((v - low) / (high - low)) * (height - 12);
        if (last === null || t - last > shape.gapMs) context.moveTo(x, y);
        else context.lineTo(x, y);
        last = t;
      }
      context.stroke();
    };

    const animate = () => {
      draw();
      frame = requestAnimationFrame(animate);
    };
    const start = () => {
      cancelAnimationFrame(frame);
      window.clearInterval(timer);
      if (reduced.matches) timer = window.setInterval(draw, 500);
      else animate();
    };
    start();
    reduced.addEventListener("change", start);
    return () => {
      reduced.removeEventListener("change", start);
      cancelAnimationFrame(frame);
      window.clearInterval(timer);
    };
  }, [store, curve]);

  return <canvas ref={ref} className="waveform" role="img" aria-label={label} />;
}
