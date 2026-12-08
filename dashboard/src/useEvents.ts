import { useEffect, useRef, useState } from "react";
import type { Snapshot } from "./api";
import { instrumentState, INSTRUMENTS, processName } from "./instruments";
import type { Link } from "./useLive";

export interface Entry { id: number; time: string; text: string; tone: "ok" | "bad" }
type Change = Omit<Entry, "id" | "time">;

const LIMIT = 12;

export function formatMs(ms: number): string {
  return ms < 1000 ? `${ms.toFixed(ms < 10 ? 1 : 0)} ms` : `${(ms / 1000).toFixed(1)} s`;
}

/** Records changes this browser actually observed. It is a view aid, not the recording. */
export function useEvents(snapshot: Snapshot | null, link: Link): Entry[] {
  const [entries, setEntries] = useState<Entry[]>([]);
  const before = useRef(new Map<string, string>());
  const next = useRef(0);

  useEffect(() => {
    const fresh: Change[] = [];
    const change = (key: string, value: string, describe: (old: string) => Change | null) => {
      const old = before.current.get(key);
      before.current.set(key, value);
      if (old === undefined || old === value) return;
      const entry = describe(old);
      if (entry) fresh.push(entry);
    };

    if (link !== "connecting") {
      change("link", link, () => link === "lost"
        ? { text: "Connection to the gateway lost", tone: "bad" }
        : { text: "Connection to the gateway restored", tone: "ok" });
    }

    if (snapshot) {
      if (snapshot.recorder.up) {
        const { recording } = snapshot.recorder;
        change("recording", String(recording), () => ({ text: recording ? "Recording started" : "Recording stopped", tone: "ok" }));
      }
      for (const instrument of INSTRUMENTS) {
        const state = instrumentState(snapshot, instrument);
        change(`stream:${instrument.id}`, state, (old) =>
          state === "receiving" ? { text: `${instrument.label}: receiving`, tone: "ok" }
          : old === "receiving" ? { text: `${instrument.label}: data unavailable`, tone: "bad" }
          : null);
      }
      for (const service of snapshot.services) {
        change(`restarts:${service.name}`, String(service.restarts), (old) =>
          service.restarts > Number(old) ? { text: `${processName(service.name)} stopped`, tone: "bad" } : null);
        // A restart can finish between two updates, so the recovery time is its own signal.
        change(`recovery:${service.name}`, String(service.last_recovery_ms), () =>
          service.last_recovery_ms === null ? null
          : { text: `${processName(service.name)} healthy again after ${formatMs(service.last_recovery_ms)}`, tone: "ok" });
      }
    }

    if (fresh.length) {
      const time = new Date().toLocaleTimeString(undefined, { hour12: false });
      const added = fresh.map((e) => ({ ...e, time, id: ++next.current })).reverse();
      setEntries((list) => [...added, ...list].slice(0, LIMIT));
    }
  }, [snapshot, link]);

  return entries;
}
