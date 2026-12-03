import { useEffect, useRef, useState } from "react";
import type { Snapshot } from "./api";
import { instrumentState, INSTRUMENTS, signalOf, type InstrumentId } from "./instruments";

export const TREND_MS = 120_000;
const STEP_MS = 1000;
const TRENDED = ["heart_rate", "spo2"] as const;

export type Trended = (typeof TRENDED)[number];
export interface Point { t: number; v: number | null }

export interface History {
  trends: Record<Trended, Point[]>;
  /** When this browser last saw each stream receiving, in performance.now() time. */
  lastReceived: Partial<Record<InstrumentId, number>>;
}

/** What this browser has seen since the page was opened. It is a view aid, not the recording. */
export function useHistory(snapshot: Snapshot | null): History {
  const [trends, setTrends] = useState<History["trends"]>({ heart_rate: [], spo2: [] });
  const lastReceived = useRef<History["lastReceived"]>({});

  useEffect(() => {
    if (!snapshot) return;
    const now = performance.now();
    for (const instrument of INSTRUMENTS) {
      if (instrumentState(snapshot, instrument) === "receiving") lastReceived.current[instrument.id] = now;
    }
    setTrends((before) => {
      let changed = false;
      const next = { ...before };
      for (const name of TRENDED) {
        const value = signalOf(snapshot, name)?.value ?? null;
        const last = before[name].at(-1);
        // One point per second, and at once when a value appears or disappears.
        if (last && now - last.t < STEP_MS && (last.v === null) === (value === null)) continue;
        next[name] = [...before[name].filter((p) => now - p.t <= TREND_MS), { t: now, v: value }];
        changed = true;
      }
      return changed ? next : before;
    });
  }, [snapshot]);

  return { trends, lastReceived: lastReceived.current };
}
