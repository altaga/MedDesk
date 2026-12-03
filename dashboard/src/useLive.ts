import { useEffect, useRef, useState } from "react";
import { ApiError, currentSession, type Snapshot } from "./api";
import { createWaveStore, pushSamples } from "./waveStore";

/** Silence after which nothing on screen may be presented as current. */
const SILENCE_MS = 1500;
const RETRY_MS = 2000;

export type Link = "connecting" | "live" | "lost";

export function useLive(onSignedOut: () => void) {
  const [snapshot, setSnapshot] = useState<Snapshot | null>(null);
  const [link, setLink] = useState<Link>("connecting");
  const [wave] = useState(createWaveStore);
  const signedOut = useRef(onSignedOut);
  signedOut.current = onSignedOut;

  useEffect(() => {
    let source: EventSource | null = null;
    let silence = 0;
    let retry = 0;
    let closed = false;

    const reopen = () => {
      source?.close();
      window.clearTimeout(silence);
      window.clearTimeout(retry);
      setLink("lost");
      setSnapshot(null);
      wave.samples = [];
      retry = window.setTimeout(async () => {
        try {
          await currentSession();
        } catch (error) {
          if (error instanceof ApiError && error.status === 401) {
            signedOut.current();
            return;
          }
        }
        if (!closed) open();
      }, RETRY_MS);
    };

    const watch = () => {
      window.clearTimeout(silence);
      silence = window.setTimeout(reopen, SILENCE_MS);
    };

    const open = () => {
      source = new EventSource("/api/live");
      watch();
      source.onmessage = (event) => {
        let next: Snapshot;
        try {
          next = JSON.parse(event.data);
        } catch {
          reopen();
          return;
        }
        watch();
        pushSamples(wave, next.now_ms, next.ecg.reset, next.ecg.samples);
        setSnapshot(next);
        setLink("live");
      };
      source.onerror = reopen;
    };

    open();
    return () => {
      closed = true;
      source?.close();
      window.clearTimeout(silence);
      window.clearTimeout(retry);
    };
  }, [wave]);

  return { snapshot, link, wave };
}
