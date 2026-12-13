# 0007 — Viewers on the web connect to the gateway by WebRTC

**Status:** Implemented.

## Context

The readings must also be visible on a public web address. The gateway's server listens only on its
loopback interface, and acquisition must not depend on the internet. A first version posted snapshots to a
web store and had the page poll it; that would have used up the free plan of the store in about six days
and lagged by one to three seconds.

## Decision

- The web side (Vercel) serves the same dashboard and only introduces a viewer to the gateway. The viewer
  leaves a WebRTC offer there; a program on the gateway (`scripts/cloud/bridge.py`) asks every 10 s,
  outwards over HTTPS and signed with HMAC-SHA256, and returns an answer. Readings then travel on an
  encrypted data channel from the gateway to the browser and are not stored on the web.
- Each viewer has its own process (`rtcpeer`, built with [libdatachannel](../../scripts/webrtc/)). It ends no
  later than the viewer's session. Three at most.
- The gateway's server is not exposed. The bridge reads it as any viewer and rebuilds what leaves field by
  field.
- *Changed 2026-12-09, at the owner's request, for demonstrations:* any signed-in web viewer may inject
  faults, with the same buttons as the operator on the gateway's page. The command travels back on the
  encrypted data channel; `rtcpeer` accepts only short one-line text, at most one message every 0.5 s, and
  ends the connection on anything else. The bridge accepts only kill or freeze of a named service, a CPU
  load of 1–60 s, or a network restart, at most one command every 2 s from all viewers together and one
  network restart every 2 minutes, and passes it to the gateway with an operator session; the gateway checks
  it again. The bridge does this only when started with the operator key (`--operator-key-file`), and the
  buttons show only while the supervisor allows faults (`--fault-injection`). Recording stays on the gateway's
  page.
- Viewing needs an access key, exchanged for a `__Host-` session cookie (HttpOnly, Secure,
  SameSite=Strict).
- Without data for 4 s the page says so and shows nothing as current.

## Consequences

- The gateway now opens a UDP port per connected viewer. Its address, local and public, is part of the
  answer given to a signed-in viewer, and a public STUN server (Cloudflare) learns the public one.
- There is no TURN relay: from networks that do not allow a direct connection the page cannot show data,
  and says so.
- The web providers (Vercel and Upstash) relay the connection descriptions, so they are trusted not to
  impersonate either side. Readings do not pass through them.
- Watching costs the store nothing. Waiting for viewers costs about 260 thousand commands a month of the
  500 thousand in the free plan; a new connection costs about 50.
- A new viewer waits up to about 10 s before data appears.
- The bridge is not supervised and does not start by itself after a reboot.
- A session cookie stays valid until it expires (8 h); signing out only removes it from that browser. To
  cut all sessions, change `SESSION_SECRET`, redeploy and restart the bridge.
- Acquisition, recording and the local dashboard work as before without the bridge or the internet.
- Since the change above, the access key is enough to kill processes on the gateway and restart its network
  from anywhere. Anyone who has it can interrupt the motion sensor and the web view, and can keep the
  instruments restarting every 2 s. To go back to watching only, start the bridge without
  `--operator-key-file` or the supervisor without `--fault-injection`.
