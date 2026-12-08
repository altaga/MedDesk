// A signed-in viewer asks the gateway for a direct WebRTC connection: it leaves its offer here and picks up
// the gateway's answer. Readings never pass through this service (docs/decisions/0007-cloud-view.md).
import { randomBytes } from "node:crypto";
import { guard, readSession, reply, same, sameOrigin, script } from "./_lib.js";

const MAX_BYTES = 10_000;
const MAX_SDP = 8000;
const ID = /^[A-Za-z0-9_-]{24}$/;

// At most 6 connection requests a minute per session, 3 waiting at once, each for 30 s.
const OFFER = `
local n = redis.call('incr', KEYS[1])
if n == 1 then redis.call('expire', KEYS[1], 60) end
if n > 6 then return 0 end
redis.call('rpush', KEYS[2], ARGV[1])
redis.call('ltrim', KEYS[2], -3, -1)
redis.call('expire', KEYS[2], 30)
return 1`;

const ANSWER = `
local n = redis.call('incr', KEYS[1])
if n == 1 then redis.call('expire', KEYS[1], 60) end
if n > 90 then return {0} end
return {1, redis.call('getdel', KEYS[2])}`;

const slowDown = () => reply(429, { error: "slow_down" }, { "Retry-After": "30" });

export const POST = guard(async (request) => {
  const session = readSession(request);
  if (!session) return reply(401, { error: "unauthorized" });
  if (!sameOrigin(request) || !same(request.headers.get("x-meddesk-csrf") ?? "", session.csrf)) {
    return reply(403, { error: "forbidden" });
  }
  if (!request.headers.get("content-type")?.startsWith("application/json")) return reply(415, { error: "bad_type" });
  if (!(Number(request.headers.get("content-length")) <= MAX_BYTES)) return reply(413, { error: "too_large" });
  let sdp: unknown;
  try {
    sdp = ((await request.json()) as { sdp?: unknown }).sdp;
  } catch {
    return reply(400, { error: "bad_request" });
  }
  // Data channel only: exactly one media section, of type application.
  if (typeof sdp !== "string" || sdp.length > MAX_SDP || !sdp.startsWith("v=0")
    || sdp.match(/^m=.*$/gm)?.length !== 1 || !/^m=application /m.test(sdp)) {
    return reply(400, { error: "bad_offer" });
  }
  const id = randomBytes(18).toString("base64url");
  const offer = JSON.stringify({ id, session: session.id, until: session.expires, at: Date.now(), sdp });
  const taken = await script(OFFER, [`md:offer-rate:${session.id}`, "md:offers"], [offer]);
  return taken ? reply(200, { id }) : slowDown();
});

export const GET = guard(async (request) => {
  const session = readSession(request);
  if (!session) return reply(401, { error: "unauthorized" });
  const id = new URL(request.url).searchParams.get("id") ?? "";
  if (!ID.test(id)) return reply(400, { error: "bad_request" });
  // The key includes the session: nobody can collect another viewer's answer.
  const [allowed, sdp] = (await script(ANSWER, [`md:answer-rate:${session.id}`, `md:answer:${session.id}:${id}`])) as
    [number, string?];
  return allowed ? reply(200, { sdp: sdp ?? null }) : slowDown();
});
