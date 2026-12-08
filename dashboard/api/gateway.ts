// The gateway's bridge (scripts/cloud/bridge.py) asks here for waiting viewers and leaves its answers.
// Authenticated by HMAC-SHA256 over "signal.<timestamp ms>.<body>".
import { command, guard, hmac, reply, same, script, settings } from "./_lib.js";

const MAX_BYTES = 10_000;
const MAX_SKEW_MS = 60_000;
const OFFER_LIFETIME_MS = 25_000;
const ID = /^[A-Za-z0-9_-]{24}$/;

// Handing out an offer accepts each timestamp once and in order, so a replayed question gets nothing.
const CLAIM = `
local last = redis.call('get', KEYS[1])
if last and tonumber(ARGV[1]) <= tonumber(last) then return {-1} end
redis.call('set', KEYS[1], ARGV[1], 'ex', 120)
local offer = redis.call('lpop', KEYS[2])
return {redis.call('llen', KEYS[2]), offer}`;

export const POST = guard(async (request) => {
  const { ingestSecret } = settings();
  const timestamp = request.headers.get("x-meddesk-timestamp") ?? "";
  const signature = request.headers.get("x-meddesk-signature") ?? "";
  if (!/^\d{13}$/.test(timestamp) || !/^[0-9a-f]{64}$/.test(signature)) return reply(401, { error: "unauthorized" });
  if (Math.abs(Date.now() - Number(timestamp)) > MAX_SKEW_MS) return reply(401, { error: "clock" });
  if (!(Number(request.headers.get("content-length")) <= MAX_BYTES)) return reply(413, { error: "too_large" });
  const body = await request.text();
  if (body.length > MAX_BYTES) return reply(413, { error: "too_large" });
  if (!same(signature, hmac(ingestSecret, `signal.${timestamp}.${body}`))) return reply(401, { error: "unauthorized" });

  let answer: { session?: unknown; id?: unknown; sdp?: unknown } | undefined;
  try {
    answer = (JSON.parse(body) as { answer?: typeof answer }).answer;
  } catch {
    return reply(400, { error: "bad_request" });
  }
  if (answer) {
    const { session, id, sdp } = answer;
    if (typeof session !== "string" || !ID.test(session) || typeof id !== "string" || !ID.test(id)
      || typeof sdp !== "string" || !sdp.startsWith("v=0")) return reply(400, { error: "bad_answer" });
    await command("SET", `md:answer:${session}:${id}`, sdp, "EX", "30", "NX");
    return reply(200, {});
  }

  // Most questions find nobody waiting: that costs a single command, which keeps the store within its free plan.
  if (!(await command("LLEN", "md:offers"))) return reply(200, { offer: null });
  const [waiting, stored] = (await script(CLAIM, ["md:last", "md:offers"], [timestamp])) as [number, string?];
  if (waiting === -1) return reply(409, { error: "replayed" });
  if (!stored) return reply(200, { offer: null });
  const { at, ...offer } = JSON.parse(stored) as { at: number };
  return reply(200, { offer: Date.now() - at < OFFER_LIFETIME_MS ? offer : null, more: waiting > 0 });
});
