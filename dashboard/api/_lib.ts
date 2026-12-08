/// <reference types="node" />
// Shared by the cloud functions (docs/decisions/0007-cloud-view.md). Everything fails closed: a missing
// setting or an unreachable store answers 503, never data.
import { createHash, createHmac, randomBytes, timingSafeEqual } from "node:crypto";

export class Unavailable extends Error {}

export function settings() {
  const env = process.env;
  const store = {
    url: env.KV_REST_API_URL || env.UPSTASH_REDIS_REST_URL || "",
    token: env.KV_REST_API_TOKEN || env.UPSTASH_REDIS_REST_TOKEN || "",
  };
  const accessKey = env.ACCESS_KEY ?? "";
  const sessionSecret = env.SESSION_SECRET ?? "";
  const ingestSecret = env.INGEST_SECRET ?? "";
  if (!store.url || !store.token || [accessKey, sessionSecret, ingestSecret].some((s) => s.length < 32)) {
    throw new Unavailable("not configured");
  }
  return { store, accessKey, sessionSecret, ingestSecret };
}

export function reply(status: number, body: unknown, headers: Record<string, string> = {}): Response {
  return new Response(JSON.stringify(body), {
    status,
    headers: { "Content-Type": "application/json", "Cache-Control": "no-store", ...headers },
  });
}

/** Any failure becomes a bare 503; details stay in the function log. */
export function guard(handler: (request: Request) => Promise<Response>) {
  return async (request: Request): Promise<Response> => {
    try {
      return await handler(request);
    } catch (error) {
      console.error("request failed:", error instanceof Error ? error.message : "unknown");
      return reply(503, { error: "unavailable" });
    }
  };
}

/** One command to the Redis store (Upstash REST API). */
export async function command(...parts: string[]): Promise<unknown> {
  const { store } = settings();
  const response = await fetch(store.url, {
    method: "POST",
    headers: { Authorization: `Bearer ${store.token}`, "Content-Type": "application/json" },
    body: JSON.stringify(parts),
    signal: AbortSignal.timeout(3000),
  });
  if (!response.ok) throw new Unavailable(`store answered ${response.status}`);
  return ((await response.json()) as { result: unknown }).result;
}

/** One atomic Lua script. Upstash bills the script and every redis call inside it as separate commands. */
export const script = (lua: string, keys: string[], args: string[] = []) =>
  command("EVAL", lua, String(keys.length), ...keys, ...args);

export const hmac = (secret: string, data: string) => createHmac("sha256", secret).update(data).digest("hex");

/** Constant-time comparison that does not reveal the length either. */
export function same(a: string, b: string): boolean {
  const digest = (s: string) => createHash("sha256").update(s).digest();
  return timingSafeEqual(digest(a), digest(b));
}

const COOKIE = "__Host-md_session";
const LIFETIME_S = 8 * 3600;
const FLAGS = "Path=/; Secure; HttpOnly; SameSite=Strict";

export interface Session { id: string; csrf: string; expires: number }

const csrfFor = (id: string) => hmac(settings().sessionSecret, `csrf.${id}`);

export function newSession(): { session: Session; cookie: string } {
  const expires = Math.floor(Date.now() / 1000) + LIFETIME_S;
  const id = randomBytes(18).toString("base64url");
  const body = `${expires}.${id}`;
  const value = `${body}.${hmac(settings().sessionSecret, `session.${body}`)}`;
  return { session: { id, csrf: csrfFor(id), expires }, cookie: `${COOKIE}=${value}; ${FLAGS}; Max-Age=${LIFETIME_S}` };
}

export const clearedCookie = `${COOKIE}=; ${FLAGS}; Max-Age=0`;

export function readSession(request: Request): Session | null {
  const value = (request.headers.get("cookie") ?? "")
    .split(";")
    .map((part) => part.trim())
    .find((part) => part.startsWith(`${COOKIE}=`))
    ?.slice(COOKIE.length + 1);
  const [expires, id, signature, extra] = value?.split(".") ?? [];
  if (!expires || !id || !signature || extra !== undefined) return null;
  if (!same(signature, hmac(settings().sessionSecret, `session.${expires}.${id}`))) return null;
  if (!(Number(expires) > Date.now() / 1000)) return null;
  return { id, csrf: csrfFor(id), expires: Number(expires) };
}

export function sameOrigin(request: Request): boolean {
  const site = request.headers.get("sec-fetch-site");
  if (site && site !== "same-origin") return false;
  return request.headers.get("origin") === `https://${request.headers.get("host")}`;
}
