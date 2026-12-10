import { useCallback, useEffect, useState } from "react";
import { ApiError, currentSession, signOut, type Session } from "./api";
import { CLOUD } from "./config";
import { Clock } from "./components/Clock";
import { Login } from "./components/Login";
import { Overview } from "./components/Overview";
import { Processes } from "./components/Processes";
import { Recordings } from "./components/Recordings";
import { Status } from "./components/Status";
import { Streams } from "./components/Streams";
import { SupervisorLog } from "./components/SupervisorLog";
import { Events } from "./components/System";
import { useEvents } from "./useEvents";
import { useHistory } from "./useHistory";
import { useLive } from "./useLive";
import { conditionOf, INSTRUMENTS, isFault } from "./instruments";

type Auth = { step: "checking" } | { step: "unreachable" } | { step: "out" } | { step: "in"; session: Session };

export function App() {
  const [auth, setAuth] = useState<Auth>({ step: "checking" });

  const check = useCallback(async () => {
    setAuth({ step: "checking" });
    try {
      setAuth({ step: "in", session: await currentSession() });
    } catch (error) {
      // Only a clear "no session" shows the sign-in form; anything else is reported as a failure.
      setAuth({ step: error instanceof ApiError && error.status === 401 ? "out" : "unreachable" });
    }
  }, []);

  useEffect(() => { void check(); }, [check]);

  if (auth.step === "checking") return <main className="login"><p role="status">Checking your session…</p></main>;
  if (auth.step === "unreachable") {
    return (
      <main className="login">
        <p role="alert">The {CLOUD ? "service" : "gateway"} cannot be reached.</p>
        <button type="button" onClick={check}>Try again</button>
      </main>
    );
  }
  if (auth.step === "out") return <Login onSignedIn={(session) => setAuth({ step: "in", session })} />;
  return <Dashboard session={auth.session} onSignedOut={() => setAuth({ step: "out" })} />;
}

function Dashboard({ session, onSignedOut }: { session: Session; onSignedOut: () => void }) {
  const { snapshot, link, waves, notice, sendFault } = useLive(session, onSignedOut);
  const entries = useEvents(snapshot, link);
  const history = useHistory(snapshot);
  const [problem, setProblem] = useState("");

  // The tab title carries the state, for whoever is looking at another window.
  const failing = snapshot ? INSTRUMENTS.filter((i) => isFault(conditionOf(snapshot, i))).length : 0;
  useEffect(() => {
    document.title = link === "lost" ? "Connection lost · MedDesk Live"
      : failing ? `${failing} to check · MedDesk Live` : "MedDesk Live";
    return () => { document.title = "MedDesk Live"; };
  }, [link, failing]);

  const leave = async () => {
    try {
      await signOut(session);
      onSignedOut();
    } catch (error) {
      if (error instanceof ApiError && error.status === 401) onSignedOut();
      else setProblem("Sign out failed. The session is still open.");
    }
  };

  return (
    <>
      <a className="skip" href="#readings">Skip to readings</a>
      <header className="bar">
        <div className="brand">
          <h1 className="wordmark">
            <img src="/meddesk-lockup-on-dark.svg" alt="MedDesk" width="141" height="18" /> <span>Live</span>
          </h1>
          <span className="caption">{CLOUD ? "Web view of a gateway on QNX" : "Instrument gateway on QNX"}</span>
        </div>
        <Status tone={link === "live" ? "ok" : link === "lost" ? "bad" : "wait"}>
          {link === "live" ? "Connected" : link === "lost" ? "Connection lost" : "Connecting…"}
        </Status>
        <span className="spacer" />
        <Clock />
        <span className="caption">Signed in as {session.role}</span>
        <button type="button" onClick={leave}>Sign out</button>
      </header>
      {problem && <p className="banner" role="alert">{problem}</p>}
      {link === "lost" && <p className="banner" role="alert">
        {CLOUD ? `${notice} Nothing below is current. Trying again…` : "Nothing below is current. Reconnecting…"}
      </p>}
      <Overview snapshot={snapshot} link={link} />
      {/*
        Reading order, also on a phone: the instruments, then what breaks and repairs them, then the rest. On a wide
        screen the processes and the supervisor log sit beside the curves, so a fault, its recovery and the streams
        that keep running are on screen together.
      */}
      <main className="board" id="readings" tabIndex={-1}>
        <div className="column main">
          <Streams snapshot={snapshot} link={link} waves={waves} history={history} />
        </div>
        <div className="column side">
          <Processes session={session} snapshot={snapshot} sendFault={sendFault} />
          <SupervisorLog snapshot={snapshot} link={link} />
        </div>
        <div className="column more">
          <Recordings session={session} snapshot={snapshot} />
          <Events entries={entries} />
        </div>
      </main>
    </>
  );
}
