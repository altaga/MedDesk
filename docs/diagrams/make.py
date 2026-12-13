"""Draws the project's diagrams as SVG and, with Playwright installed, as PNG for pages that only take images.

    python docs/diagrams/make.py          # needs: pip install playwright (uses the installed Chrome or Edge)

Every pin, rate, priority and time below comes from the firmware, config/system.example.conf,
docs/benchmarks.md or docs/research/qnx-linux-comparison.md. Change the source first, then this file.
"""
from html import escape
from math import log10
from pathlib import Path

import story
import wiring

HERE = Path(__file__).parent
INK, PAPER, ACCENT, MUTED, LINE, WARM, TINT = "#0F2A2E", "#F7F9F8", "#0B6E6C", "#4A6366", "#B9C7C8", "#A8480F", "#E3EFEE"
FONT = "'Segoe UI', 'Helvetica Neue', Arial, sans-serif"
MONO = "Consolas, 'DejaVu Sans Mono', monospace"


class Canvas:
    def __init__(self, w, h, title, desc):
        self.w, self.h, self.title, self.desc, self.out = w, h, title, desc, []

    def add(self, s):
        self.out.append(s)

    def text(self, x, y, s, size=16, fill=INK, weight=400, anchor="start", mono=False):
        self.add(f'<text x="{x}" y="{y}" font-size="{size}" fill="{fill}" font-weight="{weight}" '
                 f'text-anchor="{anchor}" font-family="{MONO if mono else FONT}">{escape(s)}</text>')

    def rect(self, x, y, w, h, fill="#FFFFFF", stroke=LINE, r=6, width=1.5, dash=None):
        d = f' stroke-dasharray="{dash}"' if dash else ""
        self.add(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{r}" fill="{fill}" stroke="{stroke}" '
                 f'stroke-width="{width}"{d}/>')

    def box(self, x, y, w, h, title, lines=(), fill="#FFFFFF", stroke=LINE, tag=None):
        self.rect(x, y, w, h, fill, stroke)
        self.text(x + 16, y + 28, title, 18, weight=600)
        for i, line in enumerate(lines):
            self.text(x + 16, y + 52 + 21 * i, line, 15, MUTED)
        if tag:
            tw = 9 * len(tag) + 16
            self.rect(x + w - tw - 10, y + 10, tw, 24, ACCENT, ACCENT, 4)
            self.text(x + w - 10 - tw / 2, y + 27, tag, 14, "#FFFFFF", 600, "middle")

    def line(self, pts, color=INK, width=2, dash=None, arrow=True):
        d = "M" + " L".join(f"{x} {y}" for x, y in pts)
        extra = (f' stroke-dasharray="{dash}"' if dash else "") + (
            f' marker-end="url(#a{color[1:]})"' if arrow else "")
        self.add(f'<path d="{d}" fill="none" stroke="{color}" stroke-width="{width}"{extra}/>')

    def save(self, name):
        marks = "".join(f'<marker id="a{c[1:]}" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" '
                        f'orient="auto-start-reverse"><path d="M0 0L10 5L0 10z" fill="{c}"/></marker>'
                        for c in (INK, ACCENT, MUTED, WARM))
        svg = (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {self.w} {self.h}" width="{self.w}" '
               f'height="{self.h}" role="img" aria-labelledby="t d"><title id="t">{escape(self.title)}</title>'
               f'<desc id="d">{escape(self.desc)}</desc><defs>{marks}</defs>'
               f'<rect width="{self.w}" height="{self.h}" fill="{PAPER}"/>\n' + "\n".join(self.out) + "\n</svg>\n")
        (HERE / f"{name}.svg").write_text(svg, encoding="utf-8", newline="\n")
        return name, self.w, self.h


def heading(c, title, sub):
    c.text(40, 50, title, 26, weight=600)
    c.text(40, 78, sub, 16, MUTED)


def architecture():
    c = Canvas(1280, 820, "Process architecture",
               "Each instrument has its own adapter process. Adapters publish to the recorder by native message. The "
               "supervisor starts and watches every process. The gateway serves the dashboard.")
    heading(c, "One process per instrument, one supervisor above them all",
            "Numbers are QNX priorities. Everything inside the frame runs on the Raspberry Pi 5.")
    c.rect(250, 104, 790, 650, "#FFFFFF", ACCENT, 8, 2)
    c.box(280, 124, 730, 84, "meddesk-supervisor",
          ["starts every process, restarts what exits, kills what sends no heartbeat for 2 s"], TINT, ACCENT, "40")
    c.box(280, 270, 230, 76, "devc-serusb", ["USB serial driver"], tag="30")
    c.box(280, 372, 230, 76, "adapter-ecg", ["parse, range, time"], tag="30")
    c.box(280, 474, 230, 76, "adapter-spo2", ["parse, range, time"], tag="30")
    c.box(280, 576, 230, 76, "adapter-accel", ["MQTT endpoint"], tag="30")
    c.box(690, 400, 320, 122, "meddesk-recorder", ["latest state of every stream", "writes a file only on request",
          "separate thread for the disk"], TINT, ACCENT, "25")
    c.box(690, 612, 320, 100, "meddesk-gateway", ["127.0.0.1 only, not root", "sessions, roles, CSRF"], tag="22")
    c.line([(395, 346), (395, 370)], INK)
    c.line([(280, 320), (264, 320), (264, 512), (278, 512)], INK)
    for y, ty, mid in ((410, 432, 600), (512, 461, 575), (614, 490, 600)):
        c.line([(510, y), (mid, y), (mid, ty), (688, ty)], ACCENT, 3)
    c.text(606, 400, "MsgSend", 15, ACCENT, 600, mono=True)
    c.line([(850, 612), (850, 524)], ACCENT, 3)
    c.text(862, 574, "MsgSend, 10/s", 15, ACCENT, 600, mono=True)
    c.line([(560, 270), (560, 210)], MUTED, 2, "5 5")
    c.text(572, 250, "heartbeat pulses and status requests", 15, MUTED)
    c.text(280, 692, "Network stack (io-sock): about 21. Ordinary programs: 10.", 15, MUTED)
    c.text(280, 716, "Nothing critical uses a socket inside the box.", 15, MUTED)
    c.box(30, 372, 180, 76, "ECG board", ["USB"])
    c.box(30, 474, 180, 76, "SpO\u2082 board", ["USB"])
    c.box(30, 576, 180, 76, "Wearable", ["Wi-Fi"])
    c.line([(210, 410), (236, 410), (236, 308), (278, 308)], INK)
    c.line([(210, 512), (236, 512), (236, 410)], INK, arrow=False)
    c.line([(210, 614), (278, 614)], INK, 2, "8 6")
    c.box(1080, 420, 180, 84, "Recordings", ["microSD, CRC each"])
    c.line([(1010, 462), (1078, 462)], INK)
    c.box(1080, 576, 180, 76, "Local page", ["through SSH"])
    c.box(1080, 678, 180, 76, "Web page", ["WebRTC, direct"])
    c.line([(1010, 636), (1045, 636), (1045, 614), (1078, 614)], INK)
    c.line([(1010, 690), (1045, 690), (1045, 716), (1078, 716)], INK)
    c.text(40, 792, "Kill one adapter and the other two keep their own memory, input and schedule.", 17, INK, 600)
    return c.save("architecture")


def priority():
    c = Canvas(1280, 470, "What an urgent request waits",
               "Median wait of a priority 30 client calling a priority 10 server while 8 threads at priority 20 use every "
               "core. QNX native message 2.3 microseconds; sockets, queues and pipes about 14.5 seconds on QNX and Linux.")
    heading(c, "Urgent client, starved server: how long does the answer take?",
            "Raspberry Pi 5. Client at 30, server at 10, eight busy threads at 20. Ten runs each. Logarithmic scale.")
    x0, x1, lo, hi = 420, 1120, -6, 2
    px = lambda s: x0 + (log10(s) - lo) / (hi - lo) * (x1 - x0)
    for e, name in ((-6, "1 \u00b5s"), (-5, ""), (-4, ""), (-3, "1 ms"), (-2, ""), (-1, ""), (0, "1 s"), (1, ""), (2, "100 s")):
        x = px(10 ** e)
        c.line([(x, 110), (x, 360)], LINE, 1, arrow=False)
        if name:
            c.text(x, 386, name, 15, MUTED, 400, "middle")
    rows = (("QNX native message", 2.3e-6, "2.3 \u00b5s median, 17 \u00b5s worst", ACCENT),
            ("QNX socket, queue or pipe", 14.5, "14.5 s", WARM), ("Linux socket, queue or pipe", 14.6, "14.6 s", WARM))
    for i, (name, value, label, color) in enumerate(rows):
        y = 150 + 80 * i
        c.text(x0 - 24, y + 6, name, 18, INK, 600, "end")
        c.line([(x0, y), (px(value), y)], color, 4, arrow=False)
        c.add(f'<circle cx="{px(value):.1f}" cy="{y}" r="9" fill="{color}" stroke="{PAPER}" stroke-width="2"/>')
        c.text(px(value) + 20, y + 6, label, 18, INK, 600)
    c.text(40, 432, "Linux can avoid this by design (server priorities, priority-inheritance futexes). On QNX it comes with the message.",
           16, MUTED)
    return c.save("priority-inheritance")


def recovery():
    c = Canvas(1280, 430, "After kill -9 on the ECG adapter",
               "The supervisor starts the replacement in under 2 ms. With the real board it reports ready after about 59 ms, "
               "and readings are back after 2.4 to 2.9 seconds. The stream is declared unavailable 1.5 seconds after the last sample.")
    heading(c, "The process is back in milliseconds. The readings take seconds.",
            "kill -9 on the ECG adapter, real board on USB. Logarithmic time since its death.")
    x0, x1, lo, hi = 100, 1200, -4, 1
    px = lambda s: x0 + (log10(s) - lo) / (hi - lo) * (x1 - x0)
    c.line([(x0, 250), (x1, 250)], INK, 2)
    for e, name in ((-4, "0.1 ms"), (-3, "1 ms"), (-2, "10 ms"), (-1, "100 ms"), (0, "1 s"), (1, "10 s")):
        c.line([(px(10 ** e), 244), (px(10 ** e), 256)], INK, 2, arrow=False)
        c.text(px(10 ** e), 280, name, 15, MUTED, 400, "middle")

    def mark(at, color, title, note, up=True):
        c.add(f'<circle cx="{at:.1f}" cy="250" r="9" fill="{color}" stroke="{PAPER}" stroke-width="2"/>')
        c.line([(at, 238), (at, 176)] if up else [(at, 262), (at, 312)], color, 2, arrow=False)
        c.text(at, 142 if up else 332, title, 18, INK, 600, "middle")
        c.text(at, 166 if up else 356, note, 15, MUTED, 400, "middle")

    d0, d1 = px(1e-4), px(2e-3)
    c.add(f'<rect x="{d0:.1f}" y="241" width="{d1 - d0:.1f}" height="18" rx="4" fill="{ACCENT}"/>')
    mid = (d0 + d1) / 2
    c.line([(mid, 238), (mid, 176)], ACCENT, 2, arrow=False)
    c.text(mid, 142, "Process relaunched", 18, INK, 600, "middle")
    c.text(mid, 166, "under 2 ms", 15, MUTED, 400, "middle")
    mark(px(59e-3), ACCENT, "Adapter reports ready", "about 59 ms")
    mark(px(1.5), WARM, "Stream marked unavailable", "1.5 s after the last sample: no old number stays on screen", up=False)
    d0, d1 = px(2.4), px(2.9)
    c.add(f'<rect x="{d0:.1f}" y="241" width="{d1 - d0:.1f}" height="18" rx="4" fill="{ACCENT}"/>')
    mid = (d0 + d1) / 2
    c.line([(mid, 238), (mid, 176)], ACCENT, 2, arrow=False)
    c.text(mid, 142, "Readings back", 18, INK, 600, "middle")
    c.text(mid, 166, "2.4 to 2.9 s", 15, MUTED, 400, "middle")
    c.text(40, 408, "First two: supervisor log, two kills with the boards plugged in. Readings: a few kills, 9 December.",
           15, MUTED)
    return c.save("recovery")


def png(made):
    from playwright.sync_api import sync_playwright
    with sync_playwright() as p:
        for channel in ("chrome", "msedge"):
            try:
                browser = p.chromium.launch(channel=channel)
                break
            except Exception:
                browser = None
        if not browser:
            raise SystemExit("no Chrome or Edge found: SVG written, PNG skipped")
        for name, w, h in made:
            page = browser.new_page(viewport={"width": w, "height": h}, device_scale_factor=2)
            page.set_content(f'<body style="margin:0">{(HERE / (name + ".svg")).read_text(encoding="utf-8")}</body>')
            page.screenshot(path=str(HERE / f"{name}.png"))
        browser.close()


if __name__ == "__main__":
    png(wiring.draw(Canvas, heading, WARM) + [architecture(), priority(), recovery()] + story.draw(Canvas, heading))
