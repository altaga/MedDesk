import { useState, type FormEvent } from "react";
import { ApiError, signIn, type Session } from "../api";
import { CLOUD } from "../config";

export function Login({ onSignedIn }: { onSignedIn: (session: Session) => void }) {
  const [key, setKey] = useState("");
  const [pending, setPending] = useState(false);
  const [problem, setProblem] = useState("");
  const [visible, setVisible] = useState(false);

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
        : `The ${CLOUD ? "service" : "gateway"} cannot be reached. Check the connection and try again.`);
      setPending(false);
    }
  };

  return (
    <main className="login">
      <h1 className="wordmark">
        <img src="/meddesk-lockup-on-dark.svg" alt="MedDesk" width="250" height="32" /> <span>Live</span>
      </h1>
      <p className="lead">What happens when one medical device fails? Should the entire system fail with it?</p>
      <form onSubmit={submit} className="panel">
        <label htmlFor="key">Access key</label>
        <input id="key" name="password" type={visible ? "text" : "password"} autoComplete="current-password" required autoFocus
          spellCheck={false} autoCapitalize="off"
          value={key} onChange={(e) => setKey(e.target.value)} aria-describedby="key-help key-problem" />
        <label className="check">
          <input type="checkbox" checked={visible} onChange={(e) => setVisible(e.target.checked)} /> Show key
        </label>
        <p id="key-help" className="caption">
          {CLOUD ? "Use the access key of this web view. It shows the gateway live and, when the gateway allows it, can inject faults into it."
            : "Use a key stored on the gateway. The viewer key only watches; the operator key can also record and inject faults."}
        </p>
        <button type="submit" className="primary" disabled={pending || !key.trim()}>{pending ? "Signing in…" : "Sign in"}</button>
        <p id="key-problem" className="message" role="alert">{problem}</p>
      </form>
    </main>
  );
}
