"""Drives the real dashboard in a browser while faults are injected. Runs on a development computer.

Needs: the services running on the target with --fault-injection, SSH key access to it, and
`pip install playwright` + `playwright install chromium`. The script opens its own SSH tunnel.

    MEDDESK_OPERATOR_KEY=$(ssh <target> sudo cat meddesk/data/secrets/operator.key) \
        python tests/integration/dashboard_e2e.py --ssh <target> --target-host <target address> --shots <dir>

The script starts the instrument simulators itself and stops them to check that values disappear.
The access key is read from the environment and is never printed.
"""

import argparse
import atexit
import os
import re
import socket
import subprocess
import sys
import time
import urllib.request
from pathlib import Path

from playwright.sync_api import expect, sync_playwright

ROOT = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser()
parser.add_argument("--ssh", required=True, help="SSH destination of the target")
parser.add_argument("--port", type=int, default=8765, help="local end of the tunnel")
parser.add_argument("--target-host", required=True, help="address the simulators send to")
parser.add_argument("--shots", default="shots")
parser.add_argument("--axe", default=str(ROOT / "dashboard/node_modules/axe-core/axe.min.js"))
args = parser.parse_args()
KEY = os.environ["MEDDESK_OPERATOR_KEY"].strip()
shots = Path(args.shots)
shots.mkdir(parents=True, exist_ok=True)
sys.stdout.reconfigure(encoding="utf-8")      # process names contain a subscript two
failures = []
URL = f"http://localhost:{args.port}/"


def open_tunnel():
    with socket.socket() as probe:
        if probe.connect_ex(("127.0.0.1", args.port)) == 0:
            raise SystemExit(f"port {args.port} is already in use: cannot control the link under test")
    process = subprocess.Popen(["ssh", "-N", "-o", "ExitOnForwardFailure=yes",
                                "-L", f"{args.port}:127.0.0.1:8080", args.ssh], stdin=subprocess.DEVNULL)
    deadline = time.monotonic() + 15
    while time.monotonic() < deadline:
        try:
            urllib.request.urlopen(URL, timeout=2).read()
            return process
        except OSError:
            if process.poll() is not None:
                break
            time.sleep(0.2)
    process.kill()
    raise SystemExit("cannot reach the gateway through SSH")


def step(name, action):
    try:
        action()
        print("ok   " + name)
    except Exception as error:  # report every step, then fail at the end
        print(f"FAIL {name}  -> {" | ".join(str(error).splitlines()[:8])[:700]}")
        failures.append(name)


def simulators():
    return subprocess.Popen([sys.executable, "-m", "meddesk_sim", "--host", args.target_host, "--duration", "600"],
                            cwd=ROOT / "simulators", stdout=subprocess.DEVNULL)


def motion_on(page):
    """The wireless motion sensor is optional for this test: expectations follow whether it is sending."""
    return "Receiving" in panel(page, "Motion").locator("header").inner_text()


def summary_text(off, on):
    names = lambda items: items[0] if len(items) == 1 else (
        f"{items[0]} and {items[1]}" if len(items) == 2 else ", ".join(items[:-1]) + f", and {items[-1]}")
    return f"{names(off)} not receiving. {names(on)} still receiving."


def panel(page, title):
    return page.locator("section.panel").filter(has=page.get_by_role("heading", name=title, exact=True))


def events(page):
    return page.locator(".events")


def accessibility(page, label):
    if not Path(args.axe).exists():
        raise RuntimeError("axe-core is not installed")
    page.evaluate(Path(args.axe).read_text(encoding="utf-8"))
    found = page.evaluate("async () => (await axe.run(document, {runOnly: ['wcag2a','wcag2aa','wcag21aa','wcag22aa']}))"
                          ".violations.map(v => v.id + ' x' + v.nodes.length)")
    assert not found, f"{label}: {found}"


sim = None
tunnel = None


@atexit.register
def stop_children():
    """Also when the run aborts: a tunnel left behind would hold the port and the caller's output."""
    for process in (sim, tunnel):
        if process and process.poll() is None:
            process.kill()


tunnel = open_tunnel()
with sync_playwright() as p:
    browser = p.chromium.launch()
    context = browser.new_context(viewport={"width": 1280, "height": 860}, color_scheme="light")
    page = context.new_page()
    errors = []
    page.on("console", lambda m: errors.append(m.text) if m.type == "error" else None)
    page.on("pageerror", lambda e: errors.append(str(e)))
    page.goto(URL)

    step("sign-in form shown", lambda: expect(page.get_by_label("Access key")).to_be_visible())
    step("accessibility: sign-in", lambda: accessibility(page, "sign-in"))

    def wrong_key():
        page.get_by_label("Access key").fill("0" * 64)
        page.get_by_role("button", name="Sign in").click()
        expect(page.get_by_role("alert")).to_contain_text("not accepted")
    step("wrong key is refused with a message", wrong_key)

    def sign_in():
        page.get_by_label("Access key").fill(KEY)
        page.get_by_role("button", name="Sign in").click()
        expect(page.get_by_text("Connected", exact=True)).to_be_visible()
    step("operator signs in and the live stream connects", sign_in)

    def storage():
        assert page.evaluate("() => localStorage.length + sessionStorage.length") == 0, "browser storage in use"
        assert page.evaluate("() => document.cookie") == "", "cookie readable by scripts"
        cookie = next(c for c in context.cookies() if c["name"] == "__Host-md_session")
        assert cookie["httpOnly"] and cookie["secure"] and cookie["sameSite"] == "Strict", cookie["name"]
    step("session only in an HttpOnly cookie", storage)

    step("before any instrument: no data, no numbers",
         lambda: expect(panel(page, "SpO₂")).to_contain_text(re.compile("No data|Unavailable")))

    sim = simulators()

    def all_receiving():
        for title in ("ECG", "SpO₂", "Blood pressure"):
            expect(panel(page, title).locator("header")).to_contain_text("Receiving", timeout=20000)
        expect(panel(page, "SpO₂").locator(".number")).to_have_text(re.compile(r"^\d+$"))
        expect(panel(page, "Blood pressure").locator(".number")).to_have_text(re.compile(r"^\d+/\d+$"))
    step("three streams receiving", all_receiving)

    def recording():
        recordings = panel(page, "Recordings")
        expect(recordings.locator("header")).to_contain_text("Not recording")
        recordings.get_by_role("button", name="Start recording").click()
        expect(recordings.locator("header")).to_have_text(re.compile("Recording$"), timeout=10000)
        expect(recordings.get_by_role("listitem").first).to_contain_text("recording now")
        recordings.get_by_role("button", name="Stop recording").click()
        expect(recordings.locator("header")).to_contain_text("Not recording", timeout=10000)
        newest = recordings.get_by_role("listitem").first
        expect(newest).not_to_contain_text("recording now")
        # Delete asks first, and only removes the recording this test has just made.
        newest.get_by_role("button", name=re.compile("^Delete")).click()
        dialog = page.get_by_role("dialog")
        expect(dialog.get_by_role("button", name="Keep it")).to_be_focused()
        accessibility(page, "delete dialog")
        before = recordings.get_by_role("listitem").count()
        dialog.get_by_role("button", name="Delete recording").click()
        expect(recordings.get_by_role("listitem")).to_have_count(before - 1, timeout=10000)
    step("operator starts, stops and deletes a recording", recording)
    step("source declared by the instrument protocol",
         lambda: expect(panel(page, "ECG")).to_contain_text("Source: simulator"))
    time.sleep(6)
    page.screenshot(path=str(shots / "live-light.png"), full_page=True)
    step("accessibility: live view", lambda: accessibility(page, "live"))

    def summary():
        expect(page.locator(".headline")).to_have_text("All streams are receiving" if motion_on(page)
            else summary_text(["Motion"], ["ECG", "SpO₂", "Blood pressure"]))
        expect(page.get_by_role("img", name=re.compile("^Oxygen saturation over the last 2 minutes"))).to_be_visible()
    step("summary line and trends reflect the live streams", summary)

    def keyboard():
        page.reload()
        expect(page.get_by_text("Connected", exact=True)).to_be_visible()
        page.keyboard.press("Tab")
        expect(page.get_by_role("link", name="Skip to readings")).to_be_focused()
        reached = []
        for _ in range(12):
            page.keyboard.press("Tab")
            if page.evaluate("() => document.activeElement === document.body"):
                break               # past the last control
            reached.append(page.evaluate("() => (document.activeElement.textContent || '').trim()"))
            outline = page.evaluate("() => getComputedStyle(document.activeElement).outlineStyle")
            assert outline != "none", f"no focus ring on {reached[-1]!r}"
        for name in ("Sign out", "Kill the ECG adapter", "Freeze the Blood pressure adapter", "Load every CPU core for 20 s"):
            assert name in reached, f"{name!r} not reachable with Tab: {reached}"
    step("keyboard reaches every control, with a visible focus ring", keyboard)

    def keyboard_fault():
        button = page.get_by_role("button", name="Kill the Blood pressure adapter")
        button.focus()
        page.keyboard.press("Enter")
        expect(page.locator(".faults .message")).to_contain_text("Killed the Blood pressure adapter")
        expect(events(page)).to_contain_text("Blood pressure adapter healthy again after", timeout=10000)
        expect(button).to_be_focused()
    step("a fault triggered from the keyboard keeps focus on its button", keyboard_fault)

    def kill_ecg():
        page.get_by_role("button", name="Kill the ECG adapter").click()
        expect(events(page)).to_contain_text("ECG adapter healthy again after", timeout=10000)
        time.sleep(4)               # longer than the staleness limits: this is new data, not the last value
        expect(panel(page, "ECG").locator("header")).to_contain_text("Receiving", timeout=10000)
        expect(panel(page, "SpO₂").locator("header")).to_contain_text("Receiving")
    step("killed ECG adapter comes back while SpO2 keeps receiving", kill_ecg)

    def freeze_spo2():
        page.get_by_role("button", name="Freeze the SpO₂ adapter").click()
        # The supervisor notices the missing heartbeats, kills the hung process and starts a new one.
        expect(events(page)).to_contain_text("SpO₂ adapter stopped", timeout=8000)
        expect(events(page)).to_contain_text("SpO₂ adapter healthy again after", timeout=8000)
        expect(panel(page, "ECG").locator("header")).to_contain_text("Receiving")
        time.sleep(5)
        expect(panel(page, "SpO₂").locator("header")).to_contain_text("Receiving", timeout=15000)
    step("hung SpO2 adapter is detected and replaced", freeze_spo2)

    def load():
        page.get_by_role("button", name="Load every CPU core").click()
        expect(page.get_by_role("button", name=re.compile("CPU load running"))).to_be_visible(timeout=3000)
        for _ in range(8):
            time.sleep(1)
            for title in ("ECG", "SpO₂", "Blood pressure"):
                expect(panel(page, title).locator("header")).to_contain_text("Receiving", timeout=500)
            expect(page.get_by_text("Connected", exact=True)).to_be_visible(timeout=500)
        page.get_by_role("button", name="Kill the ECG adapter").click()
        time.sleep(4)
        expect(panel(page, "ECG").locator("header")).to_contain_text("Receiving", timeout=5000)
        page.screenshot(path=str(shots / "under-load.png"), full_page=True)
    step("streams and dashboard stay live under CPU load, including a restart", load)

    def silence():
        sim.kill()
        sim.wait()
        for title in ("ECG", "SpO₂"):
            expect(panel(page, title).locator("header")).to_contain_text("Unavailable", timeout=6000)
        expect(panel(page, "SpO₂").locator(".number")).to_have_text("—")
        expect(panel(page, "ECG").locator(".veil")).to_have_text("ECG data unavailable")
        expect(panel(page, "SpO₂").locator(".silent")).to_contain_text("No current data for")
        expect(panel(page, "SpO₂").locator("figcaption")).to_have_text("Last 2 min seen here")
        expect(panel(page, "Blood pressure").locator("header")).to_contain_text("Unavailable", timeout=16000)
        expect(panel(page, "Blood pressure").locator(".number")).to_have_text("—")
    step("silent instruments: marked unavailable and values removed", silence)

    def partial():
        expect(page).to_have_title(re.compile(r"unavailable · MedDesk Live"))
        expect(page.locator(".headline")).to_have_text(
            summary_text(["ECG", "SpO₂", "Blood pressure"], ["Motion"]) if motion_on(page) else "No stream is receiving")
    step("summary and tab title report the loss", partial)

    page.emulate_media(color_scheme="dark")
    page.screenshot(path=str(shots / "silent-dark.png"), full_page=True)
    step("accessibility: dark, unavailable", lambda: accessibility(page, "dark"))

    def narrow():
        page.set_viewport_size({"width": 375, "height": 812})
        overflow = page.evaluate("() => document.documentElement.scrollWidth - window.innerWidth")
        assert overflow <= 0, f"horizontal overflow {overflow}px"
        page.screenshot(path=str(shots / "narrow.png"), full_page=True)
        page.set_viewport_size({"width": 1280, "height": 860})
    step("375 px wide without horizontal scrolling", narrow)

    def offline():
        global tunnel
        tunnel.kill()               # the real link between browser and gateway goes away
        tunnel.wait()
        expect(page.get_by_text("Connection lost", exact=True)).to_be_visible(timeout=5000)
        expect(panel(page, "SpO₂").locator(".number")).to_have_text("—")
        tunnel = open_tunnel()
        expect(page.get_by_text("Connected", exact=True)).to_be_visible(timeout=10000)
    step("browser loses the gateway: nothing shown as current, then reconnects", offline)

    def one_down():
        global sim
        sim = subprocess.Popen([sys.executable, "-m", "meddesk_sim", "--host", args.target_host, "--duration", "60",
                                "--ecg-pause", "8", "40"], cwd=ROOT / "simulators", stdout=subprocess.DEVNULL)
        page.emulate_media(color_scheme="light")
        expect(panel(page, "SpO₂").locator("header")).to_contain_text("Receiving", timeout=20000)
        on = ["SpO₂", "Blood pressure"] + (["Motion"] if motion_on(page) else [])
        off = ["ECG"] + ([] if "Motion" in on else ["Motion"])
        expect(page.locator(".headline")).to_have_text(summary_text(off, on), timeout=20000)
        time.sleep(3)
        page.screenshot(path=str(shots / "one-down.png"), full_page=True)
        accessibility(page, "one stream down")
        sim.kill()
        sim.wait()
    step("one silent instrument: the summary names it and the others keep receiving", one_down)

    def sign_out():
        page.get_by_role("button", name="Sign out").click()
        expect(page.get_by_label("Access key")).to_be_visible()
        page.reload()
        expect(page.get_by_label("Access key")).to_be_visible()
    step("sign out ends the session", sign_out)

    # The expected noise: refused logins/session checks and the deliberate offline period.
    unexpected = [e for e in errors if not re.search(r"401|ERR_CONNECTION_REFUSED|ERR_EMPTY_RESPONSE|ERR_INCOMPLETE_CHUNKED_ENCODING|ERR_CONNECTION_RESET", e)]
    def clean_console():
        assert not unexpected, unexpected[:3]
    step("no script or content-security-policy errors", clean_console)
    browser.close()

stop_children()
print(f"\n{len(failures)} failure(s)")
sys.exit(1 if failures else 0)
