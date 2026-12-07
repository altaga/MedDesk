import { useEffect, useState } from "react";

/** Local time of this computer, as on a bedside screen. */
export function Clock() {
  const [now, setNow] = useState(() => new Date());
  useEffect(() => {
    const timer = window.setInterval(() => setNow(new Date()), 1000);
    return () => window.clearInterval(timer);
  }, []);
  return (
    <time className="clock" dateTime={now.toISOString()}>
      {now.toLocaleTimeString(undefined, { hour12: false })}
    </time>
  );
}
