// Same contract as the gateway's /api/session, with a single read-only role.
import { clearedCookie, guard, newSession, readSession, reply, same, sameOrigin, script, settings } from "./_lib.js";

const FAILURES_PER_MINUTE = 10;

const COUNT = `
local n = redis.call('incr', KEYS[1])
if n == 1 then redis.call('expire', KEYS[1], 60) end
return n`;

export const GET = guard(async (request) => {
  const session = readSession(request);
  return session ? reply(200, { role: "viewer", csrf: session.csrf }) : reply(401, { error: "unauthorized" });
});

export const POST = guard(async (request) => {
  const { accessKey } = settings();
  if (!sameOrigin(request)) return reply(403, { error: "forbidden" });
  if (!request.headers.get("content-type")?.startsWith("application/json")) return reply(415, { error: "bad_type" });
  if (!(Number(request.headers.get("content-length")) <= 512)) return reply(413, { error: "too_large" });

  const failures = `md:fail:${request.headers.get("x-real-ip") ?? "unknown"}`;
  if (Number(await script("return redis.call('get', KEYS[1])", [failures])) >= FAILURES_PER_MINUTE) {
    return reply(429, { error: "slow_down" }, { "Retry-After": "60" });
  }
  let key: unknown;
  try {
    key = ((await request.json()) as { key?: unknown }).key;
  } catch {
    return reply(400, { error: "bad_request" });
  }
  if (typeof key !== "string" || !same(key, accessKey)) {
    await script(COUNT, [failures]);
    return reply(401, { error: "unauthorized" });
  }
  const { session, cookie } = newSession();
  return reply(200, { role: "viewer", csrf: session.csrf }, { "Set-Cookie": cookie });
});

export const DELETE = guard(async (request) => {
  const session = readSession(request);
  if (!session) return reply(401, { error: "unauthorized" });
  if (!sameOrigin(request) || !same(request.headers.get("x-meddesk-csrf") ?? "", session.csrf)) {
    return reply(403, { error: "forbidden" });
  }
  return reply(200, {}, { "Set-Cookie": clearedCookie });
});
