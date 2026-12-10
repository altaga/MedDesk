"""Connects viewers of the web page to the gateway. Runs on the gateway (Python standard library only).

    sudo python3 bridge.py --url https://<project>.vercel.app --secret-file <file> \\
         --key-file <data/secrets/viewer.key> --peer <rtcpeer> [--uid 3998]

It asks the web service, outwards over HTTPS, whether a signed-in viewer wants to connect. For each one it
starts an rtcpeer process that talks WebRTC directly to that browser, and copies into it what the gateway
shows any viewer. Readings do not pass through the web service. It is not part of acquisition: if it or the
internet stops, MedDesk carries on, and the web page says that nothing on it is current.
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


def clean(s):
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
        # The web page cannot command anything, whatever the gateway allows locally.
        "supervisor": {"up": True, "fault_injection": False, "load_remaining_ms": 0}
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


# ---- the gateway, read like any viewer (loopback, viewer key)

class Gateway:
    def __init__(self, key: str):
        self.key, self.cookie, self.lock = key, "", threading.Lock()

    def sign_in(self, stale: str) -> str:
        with self.lock:                     # one session shared by all viewers: the gateway keeps few
            if self.cookie == stale:
                connection = http.client.HTTPConnection(*GATEWAY, timeout=5)
                connection.request("POST", "/api/session", json.dumps({"key": self.key}),
                                   {"Content-Type": "application/json", "Origin": "http://%s:%d" % GATEWAY})
                response = connection.getresponse()
                response.read()
                cookie = (response.getheader("Set-Cookie") or "").split(";")[0]
                connection.close()
                if response.status != 200 or not cookie:
                    raise OSError(f"gateway sign-in answered {response.status}")
                self.cookie = cookie
            return self.cookie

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


def serve(offer: dict, args, service: Service, gateway: Gateway, slots: threading.Semaphore) -> None:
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
        listed = None
        for count, snapshot in enumerate(gateway.events()):
            shown = clean(snapshot)
            if "recordings" in shown:
                listed = shown["recordings"]
            elif listed and count % 100 == 0:       # a viewer that fell behind may have missed the change
                shown["recordings"] = listed
            peer.stdin.write(json.dumps(shown, separators=(",", ":")) + "\n")
            peer.stdin.flush()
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
    if os.getuid() == 0:        # root was only needed to read the two secrets
        os.setgid(args.uid)
        os.setuid(args.uid)

    service, gateway = Service(args.url, secret), Gateway(key)
    slots = threading.Semaphore(MAX_VIEWERS)
    reported, delay = None, args.interval
    while True:
        more = False
        try:
            reply = service.call({})
            delay = args.interval
            offer, more = reply.get("offer"), bool(reply.get("more"))
            if offer and slots.acquire(blocking=False):
                threading.Thread(target=serve, args=(offer, args, service, gateway, slots), daemon=True).start()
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
