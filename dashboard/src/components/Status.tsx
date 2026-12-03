import type { ReactNode } from "react";

/** State is carried by shape and words, never by colour alone. */
export function Status({ tone, children }: { tone: "ok" | "bad" | "wait"; children: ReactNode }) {
  return (
    <span className="status" data-tone={tone}>
      <svg viewBox="0 0 10 10" aria-hidden="true">
        {tone === "ok" ? <circle cx="5" cy="5" r="4" />
          : tone === "bad" ? <path d="M5 1 9.5 9h-9Z" />
          : <circle className="hollow" cx="5" cy="5" r="3.25" />}
      </svg>
      {children}
    </span>
  );
}
