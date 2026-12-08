import { useEffect, useRef, useState } from "react";
import { ApiError, connectionAnswer, currentSession, requestConnection, type Session, type Snapshot } from "./api";
import { CLOUD } from "./config";
import { createWaveStore, pushSamples } from "./waveStore";

/** Silence after which nothing on screen may be presented as current. */
const SILENCE_MS = 1500;
const RETRY_MS = 2000;

export type Link = "connecting" | "live" | "lost";

/** The list of recordings arrives only when it changes. */
const keepingList = (next: Snapshot) => (last: Snapshot | null): Snapshot =>
  ({ ...next, recordings: next.recordings ?? last?.recordings });

/** The gateway's own page follows its event stream. */
function useGatewayLive(_session: Session, onSignedOut: () => void) {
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
        setSnapshot(keepingList(next));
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

  return { snapshot, link, wave, notice: "" };
}

/** Web view: a WebRTC data channel straight from the gateway. The web service only introduces the two. */
const STUN = "stun:stun.cloudflare.com:3478";
const GATHER_MS = 2500;
const ANSWER_MS = 25_000;     // the gateway asks for waiting viewers every 10 s
const OPEN_MS = 15_000;
const QUIET_MS = 4000;
const RETRY_MIN_MS = 3000;
const RETRY_MAX_MS = 60_000;

const pause = (ms: number) => new Promise((done) => window.setTimeout(done, ms));

/** The offer is sent once, so it waits for this browser's addresses. */
const gathered = (peer: RTCPeerConnection) => new Promise<void>((done) => {
  const check = () => { if (peer.iceGatheringState === "complete") done(); };
  peer.addEventListener("icegatheringstatechange", check);
  window.setTimeout(done, GATHER_MS);
  check();
});

function useDirectLive(session: Session, onSignedOut: () => void) {
  const [snapshot, setSnapshot] = useState<Snapshot | null>(null);
  const [link, setLink] = useState<Link>("connecting");
  const [notice, setNotice] = useState("");
  const [wave] = useState(createWaveStore);
  const signedOut = useRef(onSignedOut);
  signedOut.current = onSignedOut;

  useEffect(() => {
    let peer: RTCPeerConnection | null = null;
    let timer = 0;
    let retry = RETRY_MIN_MS;
    let attempt = 0;
    let closed = false;

    // Each new connection costs the service a little: try again only while somebody can see the page.
    const resume = () => {
      if (document.hidden) return;
      document.removeEventListener("visibilitychange", resume);
      void connect();
    };

    const drop = (why: string) => {
      attempt++;
      window.clearTimeout(timer);
      peer?.close();
      peer = null;
      setLink("lost");
      setNotice(why);
      setSnapshot(null);
      wave.samples = [];
      timer = window.setTimeout(() => {
        if (document.hidden) document.addEventListener("visibilitychange", resume);
        else void connect();
      }, retry);
      retry = Math.min(retry * 2, RETRY_MAX_MS);
    };

    const connect = async () => {
      const mine = ++attempt;
      const current = () => !closed && mine === attempt;
      try {
        const pc = new RTCPeerConnection({ iceServers: [{ urls: STUN }] });
        peer = pc;
        const channel = pc.createDataChannel("meddesk");
        channel.onmessage = (event) => {
          if (!current()) return;
          let next: Snapshot;
          try {
            next = JSON.parse(event.data);
          } catch {
            drop("The gateway sent something unreadable.");
            return;
          }
          window.clearTimeout(timer);
          timer = window.setTimeout(() => drop("The gateway stopped sending."), QUIET_MS);
          retry = RETRY_MIN_MS;
          pushSamples(wave, next.now_ms, next.ecg.reset, next.ecg.samples);
          setSnapshot(keepingList(next));
          setLink("live");
          setNotice("");
        };
        channel.onclose = () => { if (current()) drop("The gateway closed the connection."); };

        await pc.setLocalDescription();
        await gathered(pc);
        if (!current()) return;
        const id = await requestConnection(session, pc.localDescription!.sdp);
        const deadline = Date.now() + ANSWER_MS;
        let answer: string | null = null;
        while (!answer && current() && Date.now() < deadline) {
          await pause(1000);
          if (current()) answer = await connectionAnswer(id);
        }
        if (!current()) return;
        if (!answer) {
          drop("The gateway is not answering.");
          return;
        }
        await pc.setRemoteDescription({ type: "answer", sdp: answer });
        if (!current()) return;
        timer = window.setTimeout(() => drop("This network does not allow a direct connection to the gateway."), OPEN_MS);
      } catch (error) {
        if (!current()) return;
        if (error instanceof ApiError && error.status === 401) signedOut.current();
        else drop("The connection could not be set up.");
      }
    };

    void connect();
    return () => {
      closed = true;
      window.clearTimeout(timer);
      document.removeEventListener("visibilitychange", resume);
      peer?.close();
    };
  }, [session, wave]);

  return { snapshot, link, wave, notice };
}

export const useLive = CLOUD ? useDirectLive : useGatewayLive;
