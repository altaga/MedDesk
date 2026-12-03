import { useState, type FormEvent } from "react";
import { ApiError, signIn, type Session } from "../api";

export function Login({ onSignedIn }: { onSignedIn: (session: Session) => void }) {
  const [key, setKey] = useState("");
  const [pending, setPending] = useState(false);
  const [problem, setProblem] = useState("");

  const submit = async (event: FormEvent) => {
    event.preventDefault();
    setPending(true);
    setProblem("");
    try {
      onSignedIn(await signIn(key.trim()));
    } catch (error) {
      const status = error instanceof ApiError ? error.status : 0;
      setProblem(status === 401 || status === 400 ? "That access key was not accepted."
        : status === 429 ? "Too many failed attempts. Wait a minute and try again."
        : "The gateway cannot be reached. Check the connection and try again.");
      setPending(false);
    }
  };

  return (
    <main className="login">
      <img src="/meddesk-mark.svg" alt="" width="56" height="56" />
      <h1>MedDesk Live</h1>
      <form onSubmit={submit} className="panel">
        <label htmlFor="key">Access key</label>
        <input id="key" name="password" type="password" autoComplete="current-password" required
          value={key} onChange={(e) => setKey(e.target.value)} aria-describedby="key-help key-problem" />
        <p id="key-help" className="caption">The viewer or operator key stored on the gateway.</p>
        <button type="submit" disabled={pending || !key.trim()}>{pending ? "Signing in…" : "Sign in"}</button>
        <p id="key-problem" className="message" role="alert">{problem}</p>
      </form>
      <p className="notice">Research prototype. Not a medical device. Not for clinical use.</p>
    </main>
  );
}
