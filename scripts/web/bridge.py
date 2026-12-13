"""Connects viewers of the web page to the gateway. Runs on the gateway (Python standard library only).

    sudo python3 bridge.py --url https://<project>.vercel.app --secret-file <file> \\
         --key-file <data/secrets/viewer.key> --peer <rtcpeer> [--uid 3998] \\
         [--operator-key-file <data/secrets/operator.key>]

It asks the web service, outwards over HTTPS, whether a signed-in viewer wants to connect. For each one it
starts an rtcpeer process that talks WebRTC directly to that browser, and copies into it what the gateway
shows any viewer. Readings do not pass through the web service. It is not part of acquisition: if it or the
internet stops, MedDesk carries on, and the web page says that nothing on it is current.

With --operator-key-file, a viewer may also send fault commands (the same ones as the operator buttons on the
gateway's own page) back over its data channel. Each is checked against a fixed list here, limited in rate,
and passed to the gateway with an operator session; the gateway checks it again. Nothing else a viewer sends
is acted on.
"""
import argparse
import hashlib
import hmac
import http.client
import ipaddress
import json
import math
import os
import re
import subprocess
import sys
import threading
import time
import urllib.parse

GATEWAY = ("127.0.0.1", 8080)
MAX_VIEWERS = 3         # the gateway serves four live views; one stays free for its own page
MAX_SDP = 8000
MAX_SECONDS = 8 * 3600
MAX_SAMPLES = 2000
SIGNALS = ("ecg_waveform", "heart_rate", "spo2", "accel_x", "accel_y", "accel_z",
           "pleth_waveform", "model_baseline", "model_bicep_curl",
           "model_elbow_flexion", "model_lateral_raise")
CONDITIONS = ("unknown", "no_device", "no_sensor", "standby", "bad_signal", "ok", "no_cable")
SERVICE_NAME = re.compile(r"[a-z0-9_-]{1,16}")
FAULT_GAP_S = 2.0           # between two fault commands, from all viewers together
NETWORK_GAP_S = 120.0       # between two network restarts (one takes up to two minutes)


def log(message: str) -> None:
    print(f"bridge: {message}", file=sys.stderr, flush=True)


# ---- what leaves the gateway: rebuilt field by field, anything not listed here is dropped

def number(v):
    if isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(v):
        raise ValueError("not a number")
    return v


def number_or_null(v):
    return None if v is None else number(v)


def flag(v):
    if not isinstance(v, bool):
        raise ValueError("not a flag")
    return v


def name(v):
    if not isinstance(v, str) or not re.fullmatch(r"[a-z0-9_-]{1,32}", v):
        raise ValueError("not a name")
    return v


def one_of(v, allowed):
    if v not in allowed:
        raise ValueError("unknown value")
    return v


def signal(g):
    quality = one_of(g["quality"], ("good", "degraded", "unavailable"))
    return {"device": number(g["device"]), "signal": one_of(g["signal"], SIGNALS), "quality": quality,
            "age_ms": number(g["age_ms"]),
            "value": None if quality == "unavailable" else number_or_null(g["value"])}  # never a value when lost


def recording_id(v):
    if not isinstance(v, str) or not re.fullmatch(r"md-[0-9-]{1,36}", v):
        raise ValueError("not a recording")
    return v


def recordings(l):
    return {"total": number(l["total"]),
            "items": [{"id": recording_id(r["id"]), "started": number(r["started"]), "seconds": number(r["seconds"]),
                       "bytes": number(r["bytes"]), "active": flag(r["active"])} for r in l["items"][:64]]}


def curve(c):
    return {"reset": flag(c["reset"]), "samples": [[number(t), number_or_null(v)] for t, v in c["samples"][-MAX_SAMPLES:]]}


def text(t):
    """A supervisor log line: printable ASCII, at most 100 characters."""
    if not isinstance(t, str):
        raise ValueError("text")
    return "".join(c for c in t[:100] if " " <= c <= "~" and c not in "\"\\")


def log_line(l):
    return {"seq": number(l["seq"]), "ago_ms": number(l["ago_ms"]), "text": text(l["text"])}


def fault_command(text):
    """A viewer's message, if it is exactly a fault command we allow: {"id": n, "fault": {...}}."""
    message = json.loads(text)
    if not isinstance(message, dict) or set(message) != {"id", "fault"}:
        raise ValueError("not a fault command")
    ident, fault = message["id"], message["fault"]
    if type(ident) is not int or not 0 <= ident < 2 ** 31 or not isinstance(fault, dict):
        raise ValueError("not a fault command")
    action = fault.get("action")
    if action in ("kill", "freeze") and set(fault) == {"action", "service"} \
            and isinstance(fault["service"], str) and SERVICE_NAME.fullmatch(fault["service"]):
        return ident, {"action": action, "service": fault["service"]}
    if action == "load" and set(fault) == {"action", "seconds"} and type(fault["seconds"]) is int \
            and 1 <= fault["seconds"] <= 60:
        return ident, {"action": "load", "seconds": fault["seconds"]}
    if action == "network" and set(fault) == {"action"}:
        return ident, {"action": "network"}
    raise ValueError("not a fault command")


def clean(s, commands=False):
    recorder, supervisor = s["recorder"], s["supervisor"]
    listed = {"recordings": recordings(s["recordings"])} if "recordings" in s else {}   # only when it changed
    return {
        **listed,
        "now_ms": number(s["now_ms"]),
        "recorder": {"up": True, "recording": flag(recorder["recording"]), "saving": flag(recorder["saving"]),
                     "saved": number(recorder["saved"]), "dropped": number(recorder["dropped"])}
                    if flag(recorder["up"]) else {"up": False},
        "devices": [{"id": number(d["id"]), "name": name(d["name"]), "simulated": flag(d["simulated"])}
                    for d in s["devices"][:16]],
        "states": [{"device": number(d["device"]), "name": name(d["name"]), "state": one_of(d["state"], CONDITIONS)}
                   for d in s["states"][:16]],
        "signals": [signal(g) for g in s["signals"][:32]],
        # Fault buttons show on the web only when this bridge may pass them on and the gateway allows them.
        "supervisor": {"up": True, "fault_injection": commands and flag(supervisor["fault_injection"]),
                       "load_remaining_ms": number(supervisor["load_remaining_ms"])}
                      if flag(supervisor["up"]) else {"up": False},
        "services": [{"name": name(p["name"]), "state": one_of(p["state"], ("healthy", "starting", "down")),
                      "priority": number(p["priority"]), "restarts": number(p["restarts"]),
                      "last_recovery_ms": number_or_null(p["last_recovery_ms"])} for p in s["services"][:16]],
        "log": [log_line(l) for l in s.get("log", [])[-32:]],
        "ecg": curve(s["ecg"]),
        "pleth": curve(s["pleth"]),
    }


def usable_offer(sdp):
    """A data-channel offer, without candidates that would aim the gateway at itself or at link-local hosts."""
    if not isinstance(sdp, str) or not sdp.startswith("v=0") or len(sdp) > MAX_SDP:
        raise ValueError("not an offer")
    kept = []
    for line in sdp.splitlines():
        if not line:
            continue
        if line.startswith("m=") and not line.startswith("m=application "):
            raise ValueError("offers media")
        if line.startswith("a=candidate:"):
            fields = line.split()
            try:
                address = ipaddress.ip_address(fields[4])
            except (IndexError, ValueError):
                continue                    # browsers hide LAN addresses behind .local names; not needed
            if address.is_loopback or address.is_link_local or address.is_multicast or address.is_unspecified:
                continue
        kept.append(line)
    return "\n".join(kept)


# ---- the gateway, read like any viewer (loopback, viewer key); faults go through an operator session

ORIGIN = {"Origin": "http://%s:%d" % GATEWAY}


class Gateway:
    def __init__(self, key: str):
        self.key, self.cookie, self.csrf, self.lock = key, "", "", threading.Lock()

    def sign_in(self, stale: str) -> str:
        with self.lock:                     # one session shared by all viewers: the gateway keeps few
            if self.cookie == stale:
                connection = http.client.HTTPConnection(*GATEWAY, timeout=5)
                connection.request("POST", "/api/session", json.dumps({"key": self.key}),
                                   {"Content-Type": "application/json", **ORIGIN})
                response = connection.getresponse()
                body = response.read(4096)
                cookie = (response.getheader("Set-Cookie") or "").split(";")[0]
                connection.close()
                if response.status != 200 or not cookie:
                    raise OSError(f"gateway sign-in answered {response.status}")
                self.cookie, self.csrf = cookie, json.loads(body).get("csrf", "")
            return self.cookie

    def fault(self, fault: dict) -> int:
        """Posts one checked fault command; returns the gateway's status code."""
        cookie = self.cookie or self.sign_in("")
        for _ in range(2):
            connection = http.client.HTTPConnection(*GATEWAY, timeout=5)
            connection.request("POST", "/api/fault", json.dumps(fault), {
                "Content-Type": "application/json", "Cookie": cookie, "X-MedDesk-CSRF": self.csrf, **ORIGIN})
            response = connection.getresponse()
            response.read(4096)
            connection.close()
            if response.status != 401:
                return response.status
            cookie = self.sign_in(cookie)
        return response.status

    def events(self):
        cookie = self.cookie or self.sign_in("")
        for _ in range(2):
            connection = http.client.HTTPConnection(*GATEWAY, timeout=5)
            connection.request("GET", "/api/live", headers={"Cookie": cookie})
            response = connection.getresponse()
            if response.status != 401:
                break
            connection.close()
            cookie = self.sign_in(cookie)
        if response.status != 200:
            raise OSError(f"gateway live view answered {response.status}")
        while line := response.readline():
            if line.startswith(b"data: "):
                yield json.loads(line[6:])


class FaultGate:
    """Passes viewers' fault commands to the gateway, one at a time and no faster than FAULT_GAP_S."""
    def __init__(self, operator: Gateway):
        self.operator, self.lock, self.last, self.last_network = operator, threading.Lock(), 0.0, -NETWORK_GAP_S

    def run(self, fault: dict) -> int:
        with self.lock:
            now = time.monotonic()
            if now - self.last < FAULT_GAP_S:
                return 429
            if fault["action"] == "network" and now - self.last_network < NETWORK_GAP_S:
                return 409
            self.last = now
            status = self.operator.fault(fault)
            if fault["action"] == "network" and status == 202:
                self.last_network = now
            return status


# ---- the web service, which only introduces viewers to the gateway

class Service:
    def __init__(self, url: str, secret: bytes):
        self.host, self.secret = urllib.parse.urlsplit(url).netloc, secret
        self.connection, self.lock = None, threading.Lock()

    def call(self, message: dict) -> dict:
        body = json.dumps(message, separators=(",", ":")).encode()
        with self.lock:
            for attempt in (1, 2):          # a connection kept from the last call may have been closed
                stamp = str(int(time.time() * 1000))
                signature = hmac.new(self.secret, b"signal." + stamp.encode() + b"." + body, hashlib.sha256)
                try:
                    self.connection = self.connection or http.client.HTTPSConnection(self.host, timeout=8)
                    self.connection.request("POST", "/api/gateway", body, {
                        "Content-Type": "application/json", "X-MedDesk-Timestamp": stamp,
                        "X-MedDesk-Signature": signature.hexdigest(), "User-Agent": "meddesk-bridge"})
                    response = self.connection.getresponse()
                    answer = response.read(32768)
                    break
                except (OSError, http.client.HTTPException):
                    if self.connection:
                        self.connection.close()
                    self.connection = None
                    if attempt == 2:
                        raise
        if response.status != 200:
            raise OSError(f"web service answered {response.status} {answer[:60].decode(errors='replace')}")
        return json.loads(answer)


def read_block(stream) -> str:
    lines = []
    while line := stream.readline():
        if not line.strip():
            if lines:
                return "\r\n".join(lines) + "\r\n"
            continue
        lines.append(line.strip())
    raise OSError("rtcpeer ended before answering")


def listen(peer, send, gate) -> None:
    """Reads what one viewer sends (rtcpeer prints it as "msg <text>") and answers each fault command."""
    try:
        for line in peer.stdout:
            if not line.startswith("msg "):
                continue
            try:
                ident, fault = fault_command(line[4:].strip())
            except (ValueError, TypeError):
                log("viewer: a message that is not a fault command was ignored")
                continue
            if gate is None:
                status = 403
            else:
                try:
                    status = gate.run(fault)
                except (OSError, http.client.HTTPException, ValueError):
                    status = 503
            log(f"viewer fault {fault['action']} {fault.get('service', '')} -> {status}".replace("  ", " "))
            send({"fault_reply": {"id": ident, "status": status}})
    except (OSError, ValueError):
        pass                                # the viewer left: serve() cleans up


def serve(offer: dict, args, service: Service, gateway: Gateway, gate, slots: threading.Semaphore) -> None:
    peer = None
    try:
        sdp = usable_offer(offer["sdp"])
        seconds = int(min(number(offer["until"]) - time.time(), MAX_SECONDS))   # no longer than the sign-in
        if seconds <= 0:
            return
        peer = subprocess.Popen([args.peer, str(seconds), args.stun], stdin=subprocess.PIPE,
                                stdout=subprocess.PIPE, text=True)
        peer.stdin.write(sdp + "\n\n")
        peer.stdin.flush()
        service.call({"answer": {"session": offer["session"], "id": offer["id"], "sdp": read_block(peer.stdout)}})
        while (line := peer.stdout.readline().strip()) != "open":
            if not line and peer.poll() is not None:
                return                      # rtcpeer already said why
        log("viewer connected")
        writing = threading.Lock()          # snapshots and fault replies share the pipe

        def send(message: dict) -> None:
            with writing:
                peer.stdin.write(json.dumps(message, separators=(",", ":")) + "\n")
                peer.stdin.flush()

        threading.Thread(target=listen, args=(peer, send, gate), daemon=True).start()
        listed = None
        for count, snapshot in enumerate(gateway.events()):
            shown = clean(snapshot, gate is not None)
            if "recordings" in shown:
                listed = shown["recordings"]
            elif listed and count % 100 == 0:       # a viewer that fell behind may have missed the change
                shown["recordings"] = listed
            send(shown)
    except BrokenPipeError:
        log("viewer disconnected")
    except (OSError, http.client.HTTPException, ValueError, KeyError, TypeError) as error:
        log(f"viewer: {error}")
    finally:
        if peer:
            peer.kill()
            peer.wait()
            for pipe in (peer.stdin, peer.stdout):
                try:
                    pipe.close()
                except OSError:             # unsent data for a process that is gone
                    pass
        slots.release()


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--url", required=True)
    parser.add_argument("--secret-file", required=True)
    parser.add_argument("--key-file", required=True)
    parser.add_argument("--peer", required=True)
    parser.add_argument("--operator-key-file", help="lets web viewers send fault commands (operator buttons)")
    parser.add_argument("--stun", default="stun:stun.cloudflare.com:3478")
    parser.add_argument("--interval", type=float, default=10.0, help="seconds between questions to the web service")
    parser.add_argument("--uid", type=int, default=3998)
    args = parser.parse_args()
    if not args.url.startswith("https://"):
        sys.exit("--url must be https")
    with open(args.secret_file) as f:
        secret = f.read().strip().encode()
    with open(args.key_file) as f:
        key = f.read().strip()
    operator_key = None
    if args.operator_key_file:
        with open(args.operator_key_file) as f:
            operator_key = f.read().strip()
    if os.getuid() == 0:        # root was only needed to read the two secrets
        os.setgid(args.uid)
        os.setuid(args.uid)

    service, gateway = Service(args.url, secret), Gateway(key)
    gate = FaultGate(Gateway(operator_key)) if operator_key else None
    log("web viewers may send fault commands" if gate else "web viewers can only watch")
    slots = threading.Semaphore(MAX_VIEWERS)
    reported, delay = None, args.interval
    while True:
        more = False
        try:
            reply = service.call({})
            delay = args.interval
            offer, more = reply.get("offer"), bool(reply.get("more"))
            if offer and slots.acquire(blocking=False):
                threading.Thread(target=serve, args=(offer, args, service, gateway, gate, slots), daemon=True).start()
            elif offer:
                log("too many viewers: one was not answered")
            if reported != "ok":
                log("waiting for viewers")
                reported = "ok"
        except (OSError, http.client.HTTPException, ValueError) as error:
            delay = min(delay * 2, 60.0)
            if str(error) != reported:
                reported = str(error)
                log(f"web service: {error}")
        if not more:
            time.sleep(delay)


if __name__ == "__main__":
    main()
