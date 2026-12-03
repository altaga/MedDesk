import { StrictMode } from "react";
import { createRoot } from "react-dom/client";
import { App } from "./App";
import "./tokens.css";
import "./styles.css";

createRoot(document.getElementById("root")!).render(
  <StrictMode>
    {/* Above every screen, including sign-in and failures. */}
    <p className="disclaimer" role="note">
      <strong>Hackathon prototype, proof of concept only.</strong> Not certified or approved by any medical or
      regulatory agency. Not for clinical use.
    </p>
    <App />
  </StrictMode>,
);
