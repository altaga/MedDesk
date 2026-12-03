import { useCallback, useEffect, useState } from "react";
import { ApiError, currentSession, signOut, type Session } from "./api";
import { Faults } from "./components/Faults";
import { Login } from "./components/Login";
import { Status } from "./components/Status";
import { Streams } from "./components/Streams";
import { Events, Processes, Recording } from "./components/System";
import { useEvents } from "./useEvents";
import { useLive } from "./useLive";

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
        <p role="alert">The gateway cannot be reached.</p>
        <button type="button" onClick={check}>Try again</button>
      </main>
    );
  }
  if (auth.step === "out") return <Login onSignedIn={(session) => setAuth({ step: "in", session })} />;
  return <Dashboard session={auth.session} onSignedOut={() => setAuth({ step: "out" })} />;
}

function Dashboard({ session, onSignedOut }: { session: Session; onSignedOut: () => void }) {
  const { snapshot, link, wave } = useLive(onSignedOut);
  const entries = useEvents(snapshot, link);
  const [problem, setProblem] = useState("");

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
      <header className="bar">
        <img src="/meddesk-mark.svg" alt="" width="28" height="28" />
        <h1>MedDesk Live</h1>
        <Status tone={link === "live" ? "ok" : link === "lost" ? "bad" : "wait"}>
          {link === "live" ? "Connected" : link === "lost" ? "Connection lost" : "Connecting…"}
        </Status>
        <span className="spacer" />
        <span className="caption">Signed in as {session.role}</span>
        <button type="button" onClick={leave}>Sign out</button>
      </header>
      <p className="notice">Research prototype. Not a medical device. Not for clinical use.</p>
      {problem && <p className="banner" role="alert">{problem}</p>}
      {link === "lost" && <p className="banner" role="alert">Nothing below is current. Reconnecting…</p>}
      <main className="board">
        <div className="column">
          <Streams snapshot={snapshot} wave={wave} />
          <Processes snapshot={snapshot} />
        </div>
        <div className="column">
          <Recording snapshot={snapshot} />
          <Faults session={session} snapshot={snapshot} />
          <Events entries={entries} />
        </div>
      </main>
    </>
  );
}
