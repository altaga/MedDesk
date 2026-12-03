"""Negative and positive tests against a running gateway. Run on the target, as root (reads the keys):

    sudo python3 tests/integration/gateway_api.py [--port 8080] [--keys data/secrets] [--faults]

Expects the supervisor, recorder and gateway to be running. With --faults the supervisor must have been
started with --fault-injection and the test really kills the ECG adapter.
"""

import argparse
import http.client
import json
import socket
import sys
import time

parser = argparse.ArgumentParser()
parser.add_argument("--port", type=int, default=8080)
parser.add_argument("--keys", default="data/secrets")
parser.add_argument("--faults", action="store_true")
args = parser.parse_args()

ORIGIN = f"http://127.0.0.1:{args.port}"
failures = []


def check(name, ok, detail=""):
    print(("ok   " if ok else "FAIL ") + name + ("" if ok else f"  -> {detail}"))
    if not ok:
        failures.append(name)


def call(method, path, body=None, headers=None, host=None):
    conn = http.client.HTTPConnection("127.0.0.1", args.port, timeout=5)
    headers = dict(headers or {})
    if host:
        headers["Host"] = host
    conn.request(method, path, body=body, headers=headers)
    response = conn.getresponse()
    data = response.read()
    conn.close()
    return response, data


def key(name):
    with open(f"{args.keys}/{name}.key") as handle:
        return handle.read().strip()


def login(secret, origin=ORIGIN):
    headers = {"Content-Type": "application/json"}
    if origin:
        headers["Origin"] = origin
    return call("POST", "/api/session", json.dumps({"key": secret}), headers)


def session(name):
    response, data = login(key(name))
    check(f"{name} login", response.status == 200, (response.status, data))
    cookie = response.getheader("Set-Cookie", "")
    for flag in ("__Host-md_session=", "Path=/", "Secure", "HttpOnly", "SameSite=Strict"):
        check(f"{name} cookie has {flag}", flag in cookie, cookie.split(";")[1:])
    return cookie.split(";")[0], json.loads(data)["csrf"]


def mutate(cookie, csrf, body, origin=ORIGIN, extra=None):
    headers = {"Content-Type": "application/json", "Cookie": cookie, "Origin": origin}
    if csrf:
        headers["X-MedDesk-CSRF"] = csrf
    headers.update(extra or {})
    return call("POST", "/api/fault", body, headers)


# A connection that sends nothing must be closed without an answer: a browser would take an unsolicited
# error on a spare connection as the reply to the request it sends there next.
with socket.create_connection(("127.0.0.1", args.port), timeout=10) as idle:
    unsolicited = idle.recv(256)
check("idle connection is closed without a response", unsolicited == b"", unsolicited[:40])
with socket.create_connection(("127.0.0.1", args.port), timeout=10) as partial:
    partial.sendall(b"GET / HTTP/1.1\r\n")
    answer = partial.recv(256)
check("unfinished request is refused (400)", answer.startswith(b"HTTP/1.1 400"), answer[:40])

# Unauthenticated access
for path in ("/api/snapshot", "/api/live", "/api/session", "/api/nothing"):
    response, data = call("GET", path)
    check(f"anonymous GET {path} is 401", response.status == 401, response.status)
response, _ = call("POST", "/api/fault", "{}", {"Content-Type": "application/json", "Origin": ORIGIN})
check("anonymous fault is 401", response.status == 401, response.status)
response, _ = call("GET", "/api/snapshot", headers={"Cookie": "__Host-md_session=" + "0" * 64})
check("forged session is 401", response.status == 401, response.status)

# Static files and headers
response, _ = call("GET", "/")
check("dashboard served", response.status == 200, response.status)
check("CSP present", "default-src 'self'" in (response.getheader("Content-Security-Policy") or ""))
check("nosniff present", response.getheader("X-Content-Type-Options") == "nosniff")
check("no CORS header", response.getheader("Access-Control-Allow-Origin") is None)
for path in ("/../data/secrets/operator.key", "/%2e%2e/config/system.example.conf", "/assets/../../README.md"):
    response, data = call("GET", path)
    check(f"traversal {path} is 404", response.status == 404, response.status)
response, _ = call("GET", "/", host="attacker.example")
check("foreign Host rejected", response.status == 421, response.status)

# Login
response, _ = login("0" * 64)
check("wrong key is 401", response.status == 401, response.status)
response, _ = login(key("viewer"), origin="http://attacker.example")
check("cross-origin login is 403", response.status == 403, response.status)
response, _ = login(key("viewer"), origin=None)
check("login without Origin is 403", response.status == 403, response.status)
response, _ = call("POST", "/api/session", json.dumps({"key": key("viewer"), "role": "operator"}),
                   {"Content-Type": "application/json", "Origin": ORIGIN})
check("extra field in login is 400", response.status == 400, response.status)

viewer, viewer_csrf = session("viewer")
operator, operator_csrf = session("operator")

response, data = call("GET", "/api/snapshot", headers={"Cookie": viewer})
check("viewer reads snapshot", response.status == 200, response.status)
snapshot = json.loads(data)
check("snapshot has recorder, services and ecg", {"recorder", "services", "ecg", "signals"} <= snapshot.keys())
for signal in snapshot["signals"]:
    if signal["quality"] == "unavailable":
        check(f"unavailable {signal['signal']} carries no value", signal["value"] is None, signal)

# Authorization and CSRF
body = json.dumps({"action": "load", "seconds": 1})
response, _ = mutate(viewer, viewer_csrf, body)
check("viewer cannot inject faults (403)", response.status == 403, response.status)
response, _ = mutate(operator, None, body)
check("fault without CSRF value is 403", response.status == 403, response.status)
response, _ = mutate(operator, viewer_csrf, body)
check("fault with another session's CSRF value is 403", response.status == 403, response.status)
response, _ = mutate(operator, operator_csrf, body, origin="http://attacker.example")
check("cross-origin fault is 403", response.status == 403, response.status)
response, _ = mutate(operator, operator_csrf, body, extra={"Sec-Fetch-Site": "cross-site"})
check("cross-site fetch metadata is 403", response.status == 403, response.status)
response, _ = call("DELETE", "/api/fault", headers={"Cookie": operator})
check("wrong method is 405", response.status == 405, response.status)

# Validation
time.sleep(1.5)
for bad in ('{"action":"kill"}', '{"action":"kill","service":"ecg","seconds":3}', '{"action":"load","seconds":9999}',
            '{"action":"load","seconds":-1}', '{"action":"reboot"}', '[1]', '{"action":"load","seconds":1}x',
            '{"action":"kill","service":"e\\u0063g"}'):
    response, _ = mutate(operator, operator_csrf, bad)
    check(f"invalid body {bad} is 400", response.status == 400, response.status)
with socket.create_connection(("127.0.0.1", args.port), timeout=8) as raw:
    raw.sendall(b"GET /" + b"a" * 6000 + b" HTTP/1.1\r\nHost: localhost\r\n\r\n")
    reply = raw.recv(64)
    check("oversized request refused", reply.startswith(b"HTTP/1.1 400") or reply == b"", reply[:40])

if args.faults:
    time.sleep(1.5)
    response, _ = mutate(operator, operator_csrf, '{"action":"kill","service":"gateway"}')
    check("gateway cannot be targeted (404)", response.status == 404, response.status)
    response, data = call("GET", "/api/snapshot", headers={"Cookie": operator})
    before = next(s for s in json.loads(data)["services"] if s["name"] == "ecg")["restarts"]
    response, data = mutate(operator, operator_csrf, '{"action":"kill","service":"ecg"}')
    check("operator kills ecg adapter (202)", response.status == 202, (response.status, data))
    time.sleep(1.5)
    response, data = call("GET", "/api/snapshot", headers={"Cookie": operator})
    ecg = next(s for s in json.loads(data)["services"] if s["name"] == "ecg")
    check("ecg adapter restarted and healthy", ecg["restarts"] == before + 1 and ecg["state"] == "healthy", ecg)
    print(f"     recovery reported: {ecg['last_recovery_ms']} ms")
else:
    time.sleep(1.5)
    response, data = mutate(operator, operator_csrf, body)
    check("fault injection disabled by default (403)", response.status == 403, (response.status, data))

# Logout
response, _ = call("DELETE", "/api/session", headers={"Cookie": viewer, "Origin": ORIGIN, "X-MedDesk-CSRF": viewer_csrf})
check("logout", response.status == 200, response.status)
response, _ = call("GET", "/api/snapshot", headers={"Cookie": viewer})
check("session is dead after logout", response.status == 401, response.status)

# Throttling (last, because it consumes the login budget)
statuses = [login("f" * 64)[0].status for _ in range(8)]
check("repeated wrong keys are throttled (429)", 429 in statuses, statuses)

print(f"\n{len(failures)} failure(s)")
sys.exit(1 if failures else 0)
