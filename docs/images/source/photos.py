"""Makes the labelled photos, close-ups and screen strips from the originals next to this file.

    python -B docs/images/source/photos.py          # needs: pip install pillow playwright (uses the installed Chrome)

Labels are drawn over the photos; the photos themselves are only cropped and resized.
"""
import base64
import io
import sys
from pathlib import Path

from PIL import Image

SRC = Path(__file__).parent
HERE = SRC.parent
FONT = "'Segoe UI', 'Helvetica Neue', Arial, sans-serif"
INK, PAPER, ACCENT, MUTED, WARM = "#0F2A2E", "#F7F9F8", "#0B6E6C", "#4A6366", "#A8480F"
jobs = []


def uri(im, fmt="JPEG"):
    b = io.BytesIO()
    im.save(b, fmt, quality=93) if fmt == "JPEG" else im.save(b, fmt)
    return f"data:image/{fmt.lower()};base64," + base64.b64encode(b.getvalue()).decode()


def text(x, y, s, size, fill=INK, weight=400, anchor="start"):
    return (f'<text x="{x}" y="{y}" font-size="{size}" fill="{fill}" font-weight="{weight}" text-anchor="{anchor}" '
            f'font-family="{FONT}">{s}</text>')


def svg(name, w, h, body):
    jobs.append((name, w, h, f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}">'
                             f'<rect width="{w}" height="{h}" fill="{PAPER}"/>{body}</svg>'))


def labelled(name, im, marks):
    """marks: (text, label x, label y, point x, point y); the label is centred on its x."""
    w, h = im.size
    body = f'<image href="{uri(im)}" width="{w}" height="{h}"/>'
    for s, lx, ly, px, py in marks:
        tw = 17.5 * len(s) + 44
        body += (f'<path d="M{lx} {ly} L{px} {py}" stroke="#000" stroke-opacity=".55" stroke-width="9"/>'
                 f'<path d="M{lx} {ly} L{px} {py}" stroke="#FFF" stroke-width="4"/>'
                 f'<circle cx="{px}" cy="{py}" r="11" fill="{ACCENT}" stroke="#FFF" stroke-width="4"/>'
                 f'<rect x="{lx - tw / 2}" y="{ly - 30}" width="{tw}" height="60" rx="8" fill="#FFF" stroke="{INK}" stroke-width="2"/>'
                 + text(lx, ly + 12, s, 34, weight=600, anchor="middle"))
    svg(name, w, h, body)


def photo(name):
    return Image.open(SRC / name).convert("RGB")


def crop(name, im, box, width=1280):
    im = im.crop(box)
    im = im.resize((width, round(width * im.height / im.width)), Image.LANCZOS)
    im.save(HERE / name, quality=90) if name.endswith("jpg") else im.save(HERE / name, optimize=True)


def strip(name, gif, box, frames, turn=0, step=0.1):
    """Frames of a clip side by side, each with its time and what it shows."""
    g, cell, body = Image.open(SRC / gif), 400, ""
    for i, (k, note) in enumerate(frames):
        g.seek(k)
        f = g.convert("RGB").crop(box)
        if turn:
            f = f.rotate(turn, expand=True)
        h = round((cell - 20) * f.height / f.width)
        f = f.resize(((cell - 20) * 2, h * 2), Image.LANCZOS)
        x = 10 + cell * i
        body += f'<image href="{uri(f)}" x="{x}" y="10" width="{cell - 20}" height="{h}"/>'
        body += text(x + 4, h + 50, f"{k * step:.1f} s", 28, ACCENT, 700) + text(x + 4, h + 84, note, 25)
    svg(name, cell * len(frames), h + 104, body)


ecg, spo2, m5, rpi = (photo(n) for n in ("ecg-device.jpeg", "spo2-device.jpeg", "m5stack.jpeg", "rpi.jpeg"))
screen = photo("platform.png")

# Everything on one picture.
body = ""
for i, (im, name) in enumerate(((rpi, "Raspberry Pi 5 with QNX 8.0"), (ecg, "ECG"), (spo2, "Pulse oximeter"), (m5, "Wearable"))):
    x, y = 10 + 800 * (i % 2), 10 + 520 * (i // 2)
    body += f'<image href="{uri(im.resize((1170, 658), Image.LANCZOS))}" x="{x}" y="{y}" width="780" height="439"/>' + text(x + 6, y + 486, name, 34, weight=600)
svg("the-set.jpg", 1600, 1040, body)

labelled("ecg-parts.jpg", ecg, (("ECG 3 Click (MAX30003)", 330, 90, 500, 380), ("TTGO with its screen", 250, 800, 440, 530),
                                ("Electrode cable", 1080, 70, 900, 215), ("Dry copper electrode", 1050, 800, 875, 540),
                                ("Elastic band", 1400, 700, 1400, 520)))
labelled("spo2-parts.jpg", spo2, (("Finger goes here", 330, 780, 285, 520), ("Printed clip", 250, 220, 300, 425),
                                  ("Four wires", 720, 180, 700, 350), ("TTGO inside", 1200, 700, 1200, 480)))
labelled("wearable-parts.jpg", m5, (("Link with the gateway", 1270, 110, 945, 232), ("What the model sees", 330, 110, 893, 312),
                                    ("Acceleration, in g", 1370, 420, 1085, 345)))
labelled("raspberry-parts.jpg", rpi, (("Fan", 1150, 70, 880, 290), ("USB for the two boards", 290, 720, 520, 500),
                                      ("We may have a favourite OS", 1130, 800, 900, 530)))

crop("ecg-boards.jpg", ecg, (270, 250, 730, 570))
crop("electrode.jpg", ecg, (720, 300, 1600, 740))
crop("finger-clip.jpg", spo2, (60, 320, 760, 640))
crop("wearable-screen.jpg", m5, (520, 160, 1240, 580))
g = Image.open(SRC / "spo2.gif")
g.seek(149)
crop("spo2-inside.jpg", g.convert("RGB"), (0, 60, 800, 400))

strip("ecg-screen.png", "ecg.gif", (528, 138, 628, 198), ((0, "Logo"), (30, "First beat, no number"), (75, "Beats, still no number"), (135, "Now it trusts it: 106")))
strip("spo2-screen.png", "spo2.gif", (65, 150, 118, 230), ((0, "Logo"), (60, "Settling, no number"), (91, "First estimate: 88"), (130, "Clean pulse: 98")), turn=-90)

# The dashboard, piece by piece.
screen.crop((0, 553, 1208, 902)).save(HERE / "dashboard-spo2.png", optimize=True)

# Both curves with the beats marked. Positions were read from the pixels of the capture.
GRID = (848 - 159) / 5                                           # pixels per second
BEATS = (("ECG", (68.5, 171, 275.5, 373, 470, 563, 647, 744), 250, 268), ("Pulse oximeter", (86, 195.5, 298, 401, 496, 587, 667, 758), 600, 618))
body, y = "", 30
for name, xs, top, peak in BEATS:
    part = screen.crop((16, top, 852, top + 226))
    body += text(30, y + 22, name, 30, weight=700)
    body += f'<image href="{uri(part, "PNG")}" x="30" y="{y + 100}" width="1254" height="339"/>'
    at = [30 + (x - 16) * 1.5 for x in xs]
    for a, b in zip(at, at[1:]):
        body += (f'<path d="M{a} {y + 78} H{b}" stroke="{ACCENT}" stroke-width="3"/>'
                 + text((a + b) / 2, y + 66, f"{(b - a) / 1.5 / GRID:.2f}", 24, ACCENT, 600, "middle"))
    for a in at:
        body += f'<path d="M{a} {y + 66} V{y + 98}" stroke="{ACCENT}" stroke-width="3"/>'
    period = (xs[-1] - xs[0]) / 7 / GRID
    print(name, round(60 / period, 1), "per minute")
    body += text(1310, y + 240, f"{60 / period:.0f}", 92, ACCENT, 300) + text(1314, y + 284, "beats per minute", 26, MUTED)
    y += 480
svg("two-sensors-one-heart.png", 1560, 1030, body + text(30, 1008, "Seconds between beats, measured on the dashboard capture.", 24, MUTED))

if __name__ == "__main__":
    from playwright.sync_api import sync_playwright
    with sync_playwright() as p:
        b = p.chromium.launch(channel="chrome")
        for name, w, h, s in jobs:
            page = b.new_page(viewport={"width": w, "height": h})
            page.set_content(f'<body style="margin:0">{s}</body>')
            page.wait_for_timeout(300)
            kind = {"type": "jpeg", "quality": 88} if name.endswith("jpg") else {}
            page.screenshot(path=str(HERE / name), **kind)
        b.close()
    print(len(jobs), "drawn", file=sys.stderr)
