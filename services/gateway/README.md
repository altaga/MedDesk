# gateway

Serves the dashboard and a small API from the same origin. One thread pulls state from the recorder and
supervisor over the bus every 100 ms; HTTP clients only read that copy, so they add no load to
acquisition. Unavailable streams are reported without a value.

## API

| Route | Role | Notes |
| --- | --- | --- |
| `POST /api/session` `{"key": "…"}` | public | Exchanges an access key for a session cookie |
| `GET /api/session` | viewer | Role and CSRF value |
| `DELETE /api/session` | viewer + CSRF | Sign out |
| `GET /api/live` | viewer | Server-sent events, one state object about every 100 ms |
| `GET /api/snapshot` | viewer | The same object once |
| `POST /api/recording` | operator + CSRF | `{"action":"start"\|"stop"}` or `{"action":"delete","id":"md-…"}`; 202 when accepted |
| `POST /api/fault` | operator + CSRF | `{"action":"kill"\|"freeze","service":"ecg"}` or `{"action":"load","seconds":1..60}` |

## Security model

- Listens on `127.0.0.1` only and has no TLS of its own. Remote access is through SSH:
  `ssh -L 8080:127.0.0.1:8080 <target>`, then open `http://localhost:8080`. Do not expose the port.
- Two random 256-bit keys, `viewer.key` and `operator.key`, are created on first start in
  `data/secrets/` (owner-only). Read them with `sudo cat`.
- Sessions live in memory. The cookie is `__Host-md_session; Secure; HttpOnly; SameSite=Strict`;
  idle expiry 30 minutes (an open live view counts as use), absolute expiry 8 hours, 8 sessions at most.
- Order for every request: authenticate, authorize (route, method, role, CSRF, same origin), validate.
- `Host` must be a loopback name. No CORS headers are sent. Strict Content-Security-Policy.
- Request size, time, connection (16) and live view (4) limits; failed sign-ins and per-session requests
  are rate limited. Logs contain route, outcome and role only.
- The process drops root to an unprivileged user before accepting connections. The supervisor accepts
  fault commands only from the gateway process it started, and only with `--fault-injection`.

- A connection that never sends a byte is closed without a response. Browsers open spare connections, and
  an unsolicited error waiting on one would be read as the reply to the next request.

Tests: [`tests/integration/gateway_api.py`](../../tests/integration/gateway_api.py) (negative
authentication, authorization, CSRF, validation) and
[`dashboard_e2e.py`](../../tests/integration/dashboard_e2e.py).

## Limits

- Anyone with root on the target can read the keys and recordings.
- No audit trail beyond the log, no key rotation command (delete the key file and restart), no TLS.
