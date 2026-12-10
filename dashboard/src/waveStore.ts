/** Recent curve samples, kept outside React state so 300 samples/s never re-render the page. */

import type { Curve } from "./api";

export const WINDOW_MS = 6000;

export type Sample = [number, number | null];

export interface WaveStore {
  samples: Sample[];
  serverNow: number;
  receivedAt: number;
}

export function createWaveStore(): WaveStore {
  return { samples: [], serverNow: 0, receivedAt: 0 };
}

export interface Waves { ecg: WaveStore; pleth: WaveStore }

export const createWaves = (): Waves => ({ ecg: createWaveStore(), pleth: createWaveStore() });

export function clearWaves(waves: Waves) {
  waves.ecg.samples = [];
  waves.pleth.samples = [];
}

export function pushWaves(waves: Waves, message: { now_ms: number; ecg: Curve; pleth: Curve }) {
  if (message.ecg.reset) waves.ecg.samples = [];
  pushSamples(waves.ecg, message.now_ms, false, evenly(waves.ecg.samples.at(-1)?.[0], message.ecg.samples, ECG_STEP_MS));
  if (message.pleth.reset) waves.pleth.samples = [];
  pushSamples(waves.pleth, message.now_ms, false, evenly(waves.pleth.samples.at(-1)?.[0], message.pleth.samples, PLETH_STEP_MS));
}

const ECG_STEP_MS = 1000 / 128;   // the MAX30003 samples at 128 a second, on its own clock
const PLETH_STEP_MS = 20;         // the oximeter, 50 a second

/**
 * Both boards sample at a fixed rate, but their lines reach the gateway in bursts (the ECG board empties the
 * chip's FIFO a block at a time), and are timed on arrival, so a burst lands within a few milliseconds. They
 * are drawn evenly spaced, following the arrival times slowly; a real pause stays a gap.
 * Only the drawing: recordings keep the arrival times.
 */
function evenly(last: number | undefined, samples: Sample[], step: number): Sample[] {
  return samples.map(([t, v]) => {
    const due = last === undefined ? t : last + step;
    last = Math.abs(t - due) < 200 ? due + 0.05 * (t - due) : t;
    return [last, v];
  });
}

function pushSamples(store: WaveStore, serverNow: number, reset: boolean, samples: Sample[]) {
  if (reset) store.samples = [];
  for (const sample of samples) store.samples.push(sample);
  store.serverNow = serverNow;
  store.receivedAt = performance.now();
  const oldest = serverNow - WINDOW_MS - 1000;
  const keep = store.samples.findIndex(([t]) => t >= oldest);
  if (keep !== 0) store.samples.splice(0, keep < 0 ? store.samples.length : keep);
}
