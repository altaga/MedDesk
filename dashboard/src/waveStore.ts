/** Recent ECG samples, kept outside React state so 250 samples/s never re-render the page. */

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

export function pushSamples(store: WaveStore, serverNow: number, reset: boolean, samples: Sample[]) {
  if (reset) store.samples = [];
  for (const sample of samples) store.samples.push(sample);
  store.serverNow = serverNow;
  store.receivedAt = performance.now();
  const oldest = serverNow - WINDOW_MS - 1000;
  const keep = store.samples.findIndex(([t]) => t >= oldest);
  if (keep !== 0) store.samples.splice(0, keep < 0 ? store.samples.length : keep);
}
