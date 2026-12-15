"""Makes the four images of the Devpost story in docs/images/dev-img/.

    python -B docs/images/source/devpost.py [1-5 ...]   # all images, or only those numbered; needs: pip install pillow playwright (uses the installed Chrome or Edge)

Only real material goes in: the photos next to this file, and dashboard captures from the 9 December run with the
boards plugged in. Photos and captures are cropped and resized, never edited. Priorities come from
services/system.example.conf, the 2 s heartbeat limit from services/supervisor.c, 0.433 ms from the supervisor log, 3.2–3.5 s (both USB instruments back) from docs/benchmarks.md, the codelab runs from docs/codelab/README.md.
"""
import base64
import io
from html import escape
from pathlib import Path

from PIL import Image

SRC = Path(__file__).parent
IMAGES = SRC.parent
OUT = IMAGES / "dev-img"

BG, SCREEN, SURFACE, RAISED = "#09191C", "#0C2125", "#0F2A2E", "#16363B"
INK, MUTED, DIM = "#F7F9F8", "#9DB5B7", "#5E7C7F"
TEAL, ECG, VIOLET, AMBER = "#4FC3BE", "#6BE38D", "#B6A4F7", "#E8B866"
BORDER = "rgba(247,249,248,.14)"
FONT = "'Segoe UI', 'Helvetica Neue', Arial, sans-serif"
MONO = "Consolas, 'DejaVu Sans Mono', monospace"
LOCKUP = (IMAGES / "logo" / "meddesk-lockup-on-dark.svg").read_text(encoding="utf-8")


def uri(path, fmt="JPEG", box=None, width=None):
    im = Image.open(path).convert("RGB")
    if box:
        im = im.crop(box)
    if width and im.width > width:
        im = im.resize((width, round(width * im.height / im.width)), Image.LANCZOS)
    b = io.BytesIO()
    im.save(b, fmt, quality=92) if fmt == "JPEG" else im.save(b, fmt)
    return f"data:image/{fmt.lower()};base64," + base64.b64encode(b.getvalue()).decode()


def page(w, h, body, css=""):
    return (f'<!doctype html><html><head><meta charset="utf-8"><style>'
            f'*{{box-sizing:border-box;margin:0}}body{{width:{w}px;height:{h}px;background:{BG};color:{INK};'
            f'font-family:{FONT};overflow:hidden;position:relative}}{css}</style></head><body>{body}</body></html>')


# ---------------------------------------------------------------- 1. hero
def hero():
    W, H, G = 1920, 1080, 10
    left_w = 1270
    right_w = W - left_w - G
    tile_h = (H - 2 * G) / 3
    tiles = [
        ("ecg-device.jpeg", "ECG", "USB serial", "50% 50%"),
        ("spo2-device.jpeg", "Pulse oximeter", "USB serial", "45% 55%"),
        ("wearable-ok.jpeg", "Wearable", "Wi-Fi, MQTT", "50% 50%"),
    ]
    css = (f".t{{position:absolute;overflow:hidden;background:{SCREEN}}}.t img{{width:100%;height:100%;object-fit:cover}}"
           f".chip{{position:absolute;left:24px;bottom:22px;padding:10px 16px 11px;border-radius:10px;"
           f"background:rgba(9,25,28,.82);border:1px solid {BORDER}}}"
           f".chip b{{display:block;font-size:26px;font-weight:600;line-height:1.1}}"
           f".chip span{{display:block;font-size:17px;color:{MUTED};margin-top:3px}}"
           f".logo{{position:absolute;left:48px;top:44px;width:330px}}.logo svg{{width:100%;height:auto;display:block}}"
           f".tag{{position:absolute;left:50px;top:118px;font-size:24px;color:{MUTED}}}")
    body = (f'<div class="t" style="left:0;top:0;width:{left_w}px;height:{H}px">'
            f'<img src="{uri(SRC / "rpi.jpeg")}" style="object-position:52% 60%"></div>'
            f'<div class="logo">{LOCKUP}</div>'
            f'<div class="tag">Connected by design. Resilient by necessity.</div>'
            f'<div class="chip" style="left:48px;bottom:44px"><b>Gateway</b><span>Raspberry Pi 5, QNX 8.0</span></div>')
    for i, (name, title, sub, pos) in enumerate(tiles):
        top = i * (tile_h + G)
        body += (f'<div class="t" style="left:{left_w + G}px;top:{top}px;width:{right_w}px;height:{tile_h}px">'
                 f'<img src="{uri(SRC / name)}" style="object-position:{pos}">'
                 f'<div class="chip"><b>{title}</b><span>{sub}</span></div></div>')
    return "1-hero.jpg", W, H, page(W, H, body, css)


# ---------------------------------------------------------------- 2. dashboard
def dashboard():
    W, H, P = 2000, 1150, 50
    shot = IMAGES / "dashboard.png"                       # 1900 x 1023, 18:58:32, boards plugged in
    css = (f".shot{{position:absolute;left:{P}px;top:{P + 26}px;width:1900px;height:1023px;border:1px solid {BORDER};"
           f"border-radius:12px;overflow:hidden}}"
           f".call{{position:absolute;display:flex;gap:12px;align-items:center;padding:10px 18px 10px 10px;"
           f"border-radius:999px;background:{TEAL};color:{BG};font-size:22px;font-weight:600;"
           f"box-shadow:0 0 0 6px rgba(9,25,28,.85)}}"
           f".call i{{font-style:normal;width:34px;height:34px;border-radius:50%;background:{BG};color:{TEAL};"
           f"display:grid;place-items:center;font-size:19px}}"
           f".cap{{position:absolute;left:{P}px;top:14px;font-size:20px;color:{MUTED}}}")
    body = (f'<div class="cap">The MedDesk dashboard, live from the gateway on QNX, 9 December, real boards</div>'
            f'<div class="shot"><img src="{uri(shot, "PNG")}" width="1900" height="1023"></div>'
            f'<div class="call" style="left:470px;top:910px"><i>1</i>Three instruments, each with its own state</div>'
            f'<div class="call" style="left:1560px;top:212px"><i>2</i>Six independent processes</div>'
            f'<div class="call" style="left:1440px;top:700px"><i>3</i>Supervisor log</div>')
    return "2-dashboard.png", W, H, page(W, H, body, css)


# ---------------------------------------------------------------- 3. architecture
class Svg:
    def __init__(self):
        self.out = []

    def add(self, s):
        self.out.append(s)

    def text(self, x, y, s, size=18, fill=INK, weight=400, anchor="start", mono=False):
        self.add(f'<text x="{x}" y="{y}" font-size="{size}" fill="{fill}" font-weight="{weight}" '
                 f'text-anchor="{anchor}" font-family="{MONO if mono else FONT}">{escape(s)}</text>')

    def rect(self, x, y, w, h, fill=SURFACE, stroke=BORDER, r=10, width=1.5, dash=None):
        d = f' stroke-dasharray="{dash}"' if dash else ""
        self.add(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{r}" fill="{fill}" stroke="{stroke}" '
                 f'stroke-width="{width}"{d}/>')

    def box(self, x, y, w, h, title, lines=(), tag=None, fill=SURFACE, stroke=BORDER, color=INK, dash=None):
        self.rect(x, y, w, h, fill, stroke, dash=dash)
        self.text(x + 18, y + 34, title, 21, color, 600)
        for i, s in enumerate(lines):
            self.text(x + 18, y + 61 + 23 * i, s, 16, MUTED)
        if tag:
            tw = 12 * len(tag) + 18
            self.rect(x + w - tw - 12, y + 14, tw, 28, TEAL, TEAL, 6)
            self.text(x + w - 12 - tw / 2, y + 34, tag, 16, BG, 700, "middle")

    def line(self, pts, color=INK, width=2.5, dash=None, arrow=True):
        d = "M" + " L".join(f"{x} {y}" for x, y in pts)
        extra = (f' stroke-dasharray="{dash}"' if dash else "") + (f' marker-end="url(#a{color[1:]})"' if arrow else "")
        self.add(f'<path d="{d}" fill="none" stroke="{color}" stroke-width="{width}"{extra}/>')

    def svg(self, w, h):
        marks = "".join(f'<marker id="a{c[1:]}" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="6" markerHeight="6" '
                        f'orient="auto-start-reverse"><path d="M0 0L10 5L0 10z" fill="{c}"/></marker>'
                        for c in (INK, TEAL, MUTED, VIOLET, DIM))
        return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}">'
                f'<defs>{marks}</defs>' + "".join(self.out) + "</svg>")


def architecture():
    W, H = 1920, 1180
    c = Svg()
    c.text(60, 70, "One process per instrument, on a microkernel", 38, INK, 600)
    c.text(60, 108, "Numbers are QNX priorities. Drivers, adapters and services are ordinary processes, each in its own "
                    "memory: any of them can die and be restarted while the rest keep running.", 19, MUTED)

    # instruments (outside the gateway)
    c.text(60, 230, "INSTRUMENTS", 15, DIM, 700)
    c.box(60, 400, 260, 100, "ECG board", ["USB serial, 128 samples/s"])
    c.box(60, 560, 260, 100, "SpO₂ board", ["USB serial"])
    c.box(60, 800, 260, 100, "Wearable", ["Wi-Fi, MQTT 3.1.1"])

    # the gateway frame
    c.rect(390, 180, 1150, 930, "none", TEAL, 16, 2)
    c.text(414, 214, "RASPBERRY PI 5  ·  QNX 8.0", 15, TEAL, 700)

    c.box(420, 236, 1090, 92, "meddesk-supervisor", ["starts every process, restarts what exits, kills what sends no "
                                                    "heartbeat for 2 s"], "40", RAISED, TEAL)

    c.box(420, 400, 300, 120, "devc-serusb", ["USB serial driver,", "a process like any other"], "30")
    c.box(420, 790, 300, 120, "io-sock", ["network stack,", "also a process"], "~21", stroke=DIM, dash="6 5")
    c.box(790, 380, 300, 110, "adapter-ecg", ["parse, range, time stamp"], "30")
    c.box(790, 545, 300, 110, "adapter-spo2", ["parse, range, time stamp"], "30")
    c.box(790, 795, 300, 110, "adapter-accel", ["MQTT endpoint"], "30")
    c.box(1170, 430, 340, 170, "meddesk-recorder", ["latest state of every stream,", "never shows an old value",
                                                   "as current"], "25", RAISED, TEAL)
    c.box(1170, 770, 340, 140, "meddesk-gateway", ["127.0.0.1 only, not root,", "sessions and roles"], "22")

    # microkernel
    c.rect(420, 980, 1090, 100, "#0B3B3D", TEAL, 10, 2)
    c.text(965, 1020, "QNX Neutrino microkernel", 24, INK, 600, "middle")
    c.text(965, 1052, "message passing (MsgSend / MsgReceive)  ·  priority scheduling and inheritance  ·  "
                      "memory protection", 17, MUTED, 400, "middle")

    # outside the frame
    c.box(1610, 455, 250, 110, "Recordings", ["microSD, on request"])
    c.box(1610, 790, 250, 120, "Dashboard", ["browser: local page", "or WebRTC"])

    # data paths
    c.line([(320, 450), (420, 450)])
    c.line([(320, 610), (360, 610), (360, 480), (420, 480)])
    c.line([(720, 435), (790, 435)])
    c.line([(720, 490), (755, 490), (755, 600), (790, 600)])
    c.line([(320, 850), (420, 850)], VIOLET, dash="9 7")
    c.line([(720, 850), (790, 850)], VIOLET)
    for y0, y1 in ((435, 470), (600, 515), (850, 560)):
        c.line([(1090, y0), (1130, y0), (1130, y1), (1170, y1)], TEAL, 3)
    c.text(1145, 700, "MsgSend", 17, TEAL, 700, "start", True)
    c.line([(1340, 770), (1340, 600)], TEAL, 3)
    c.text(1352, 700, "MsgSend, 10/s", 17, TEAL, 700, "start", True)
    c.line([(1510, 515), (1610, 510)])
    c.line([(1510, 850), (1610, 850)])

    # supervision
    for x, y in ((570, 400), (1340, 430)):
        c.line([(x, y), (x, 328)], DIM, 2, "5 6")
    c.text(590, 362, "sees every exit through waitpid, and silence through missing heartbeats", 16, DIM)
    # kernel underneath everything
    c.text(965, 958, "between MedDesk services: only kernel messages and pulses, no sockets",
           16, DIM, 400, "middle")

    c.text(60, 1150, "Kill one box inside the frame and the supervisor brings it back; the instruments that do not "
                     "depend on it keep reading.", 20, INK, 600)
    return "3-architecture.png", W, H, page(W, H, c.svg(W, H))


# ---------------------------------------------------------------- 4. USB driver failure and recovery
def recovery():
    W, H = 2510, 930
    PW, S = 1170, 1170 / 1900                              # each capture is 1900 x 1023
    ph = round(1023 * S)
    left_x, right_x, top = 50, 50 + PW + 70, 250

    def outline(x, y, box, color, label):
        bx, by, bw, bh = (round(v * S) for v in box)
        return (f'<div style="position:absolute;left:{x + bx}px;top:{y + by}px;width:{bw}px;height:{bh}px;'
                f'border:4px solid {color};border-radius:10px"></div>'
                f'<div style="position:absolute;left:{x + bx + 12}px;top:{y + by + bh - 46}px;padding:5px 12px;'
                f'border-radius:7px;background:{color};color:{BG};font-size:19px;font-weight:700">{label}</div>')

    css = (f".shot{{position:absolute;top:{top}px;width:{PW}px;height:{ph}px;border:1px solid {BORDER};"
           f"border-radius:12px;overflow:hidden}}.shot img{{width:100%;height:100%}}"
           f".time{{position:absolute;top:44px;font:700 22px {MONO};letter-spacing:1px}}"
           f".h{{position:absolute;top:82px;font-size:36px;font-weight:600}}"
           f".s{{position:absolute;top:140px;font-size:21px;color:{MUTED};line-height:1.45;width:{PW}px}}"
           f".arrow{{position:absolute;left:{left_x + PW + 8}px;top:{top + ph / 2 - 28}px;width:54px;height:56px}}")
    body = (f'<div class="time" style="left:{left_x}px;color:{AMBER}">18:58:12</div>'
            f'<div class="h" style="left:{left_x}px">The shared USB driver is killed</div>'
            f'<div class="s" style="left:{left_x}px">ECG and SpO₂ lose their boards and say <b style="color:{AMBER}">No '
            f'device</b>. Motion comes over Wi-Fi and keeps streaming.<br>The supervisor log shows the driver running '
            f'again after 0.433 ms.</div>'
            f'<div class="shot" style="left:{left_x}px"><img src="{uri(IMAGES / "driver-killed.png", "PNG")}"></div>'
            + outline(left_x, top, (0, 718, 1210, 305), VIOLET, "Motion: still OK")
            + f'<div class="time" style="left:{right_x}px;color:{TEAL}">RECOVERED</div>'
            f'<div class="h" style="left:{right_x}px">Both instruments back in 3.2–3.5 s</div>'
            f'<div class="s" style="left:{right_x}px">3 of 3 instruments OK, 6 of 6 processes healthy.<br>'
            f'Nobody restarted the Raspberry Pi.</div>'
            f'<div class="shot" style="left:{right_x}px"><img src="{uri(IMAGES / "dashboard.png", "PNG")}"></div>'
            + outline(right_x, top, (0, 150, 1210, 695), TEAL, "ECG and SpO₂: back")
            + outline(right_x, top, (0, 848, 1210, 175), VIOLET, "Motion: never stopped")
            + f'<svg class="arrow" viewBox="0 0 54 56"><path d="M4 28H44M30 12L46 28L30 44" fill="none" '
              f'stroke="{TEAL}" stroke-width="6" stroke-linecap="round" stroke-linejoin="round"/></svg>')
    return "4-usb-driver-recovery.png", W, H, page(W, H, body, css)


# ---------------------------------------------------------------- 5. codelab: message against socket
def codelab():
    """Three runs from docs/codelab/README.md, Raspberry Pi 5, QNX 8.0. Worst call in ms, and calls made in 8 s."""
    import math
    runs = [(0.009, 13332), (0.007, 13119), (0.009, 13897)]
    W, H = 1920, 1080
    c = Svg()
    c.text(60, 78, "One urgent client, one busy CPU, two ways to ask the same server", 40, INK, 600)
    c.text(60, 120, "MedDesk codelab on a Raspberry Pi 5 with QNX 8.0. Same server, same request, same load: "
                    "only the way the client calls changes.", 20, MUTED)

    # ---- left: who runs
    x0, y0 = 60, 200
    c.text(x0, y0, "WHO RUNS WHILE THE LOAD RUNS", 15, DIM, 700)
    ladder_top, step = y0 + 50, 150
    rows = [(30, "codelab_client", "calls the server every millisecond", INK),
            (20, "load", "8 threads that only compute, 15 s", AMBER),
            (10, "codelab_server", "answers a one-byte request", INK)]
    for i, (prio, name, sub, color) in enumerate(rows):
        y = ladder_top + i * step
        c.rect(x0, y, 92, 92, RAISED, BORDER, 10)
        c.text(x0 + 46, y + 58, str(prio), 34, color, 700, "middle", True)
        c.text(x0 + 116, y + 42, name, 24, color, 600, "start", name != "load")
        c.text(x0 + 116, y + 72, sub, 17, MUTED)
    c.text(x0, ladder_top + 3 * step + 6, "priority (higher runs first)", 15, DIM)
    srv, cli = ladder_top + 2 * step + 46, ladder_top + 46
    c.line([(560, srv), (560, cli + 14)], TEAL, 4)
    c.text(586, (srv + cli) / 2 - 12, "MsgSend: the server", 19, TEAL, 600)
    c.text(586, (srv + cli) / 2 + 14, "runs at 30, above the load", 19, TEAL, 600)
    c.text(586, srv + 52, "Socket: the server stays at 10", 19, AMBER, 600)

    # the two outcomes, side by side below the ladder
    oy, ow, oh = ladder_top + 3 * step + 40, 400, 190
    c.box(x0, oy, ow, oh, "MsgSend", ["The kernel knows which thread", "must answer, and runs it at the",
                                      "client's priority: 30, above the load.", "", "Server inherits 10 → 30"],
          fill=SURFACE, stroke=TEAL, color=TEAL)
    c.box(x0 + ow + 30, oy, ow, oh, "Unix domain socket", ["A write names no thread, so the", "server stays at 10, under the load.",
                                                           "The client waits for something", "less important than itself."],
          fill=SURFACE, stroke=AMBER, color=AMBER)

    # ---- right: measured worst call, log scale
    gx, gy, gw = 1000, 260, 860
    c.text(gx, 200, "SLOWEST CALL IN EACH RUN  ·  LOG SCALE", 15, DIM, 700)
    for k, (color, name) in enumerate(((TEAL, "MsgSend"), (AMBER, "Unix domain socket"))):
        lx = gx + 520 + k * 140
        c.rect(lx, 186, 16, 16, color, color, 3)
        c.text(lx + 24, 200, name, 16, MUTED)
    lo, hi = -3, 5                                    # 0.001 ms .. 100 s
    def px(ms):
        return gx + 150 + (math.log10(ms) - lo) / (hi - lo) * (gw - 150)
    axis_y = gy + 6 * 70 + 30
    for e in range(lo, hi + 1):
        x = px(10 ** e)
        c.add(f'<line x1="{x}" y1="{gy - 10}" x2="{x}" y2="{axis_y}" stroke="{BORDER}" stroke-width="1"/>')
        label = {-3: "1 µs", 0: "1 ms", 3: "1 s"}.get(e)
        if label:
            c.text(x, axis_y + 28, label, 16, MUTED, 400, "middle")
    bar_h, base = 34, px(10 ** lo)
    for i, (msg, sock) in enumerate(runs):
        for j, (ms, color, text) in enumerate(((msg, TEAL, f"{msg * 1000:.0f} µs"),
                                               (sock, AMBER, f"{sock / 1000:.1f} s"))):
            y = gy + (2 * i + j) * 70
            if j == 0:
                c.text(gx, y + 24, f"Run {i + 1}", 18, INK, 600)
            c.rect(base, y, px(ms) - base, bar_h, color, color, 4)
            c.text(px(ms) + 12, y + 24, text, 19, color, 700, "start", True)

    # call counts
    ky = axis_y + 80
    c.rect(gx, ky, 410, 150, SURFACE, TEAL, 10)
    c.text(gx + 24, ky + 66, "4001", 52, TEAL, 700, "start", True)
    c.text(gx + 24, ky + 108, "calls answered in 8 s, every run", 18, MUTED)
    c.rect(gx + 450, ky, 410, 150, SURFACE, AMBER, 10)
    c.text(gx + 474, ky + 66, "1", 52, AMBER, 700, "start", True)
    c.text(gx + 474, ky + 108, "call, answered when the load ended", 18, MUTED)

    c.text(60, 1040, "This shows one mechanism, priority inheritance, not that QNX is faster: on idle Unix sockets "
                     "and pipes Linux was faster in our comparison.", 18, DIM)
    return "5-codelab-message-vs-socket.png", W, H, page(W, H, c.svg(W, H))


def render(jobs):
    from playwright.sync_api import sync_playwright
    OUT.mkdir(exist_ok=True)
    with sync_playwright() as p:
        browser = None
        for channel in ("chrome", "msedge"):
            try:
                browser = p.chromium.launch(channel=channel)
                break
            except Exception:
                pass
        if not browser:
            raise SystemExit("no Chrome or Edge found")
        for name, w, h, html in jobs:
            pg = browser.new_page(viewport={"width": w, "height": h})
            pg.set_content(html, wait_until="load")
            target = OUT / name
            if name.endswith(".jpg"):
                pg.screenshot(path=str(target), type="jpeg", quality=90)
            else:
                pg.screenshot(path=str(target))
            print(target, target.stat().st_size // 1024, "KB")
        browser.close()


if __name__ == "__main__":
    import sys
    jobs = {"1": hero, "2": dashboard, "3": architecture, "4": recovery, "5": codelab}
    render([jobs[k]() for k in (sys.argv[1:] or jobs)])
