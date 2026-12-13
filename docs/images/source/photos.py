"""Makes the labelled photos, close-ups and dashboard panels from the originals next to this file.

    python -B docs/images/source/photos.py          # needs: pip install pillow playwright (uses the installed Chrome)

Labels are drawn over the photos; the photos themselves are only cropped and resized.
"""
import base64
import io
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageFilter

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


ecg, spo2, m5, rpi = (photo(n) for n in ("ecg-device.jpeg", "spo2-device.jpeg", "wearable-angle.jpeg", "rpi.jpeg"))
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
labelled("wearable-parts.jpg", photo("wearable-no-link.jpeg"), (("Link with the gateway", 1390, 130, 1092, 255),
         ("What the model sees", 215, 200, 520, 325), ("Acceleration, in g", 1385, 640, 1085, 530)))
labelled("raspberry-parts.jpg", rpi, (("Fan", 1150, 70, 880, 290), ("USB for the two boards", 290, 720, 520, 500),
                                      ("We may have a favourite OS", 1130, 800, 900, 530)))

# The photo is upright; a dark frame gives it the shape of the others and room for the labels.
upright = photo("ecg-click.jpeg").crop((0, 330, 900, 1300)).resize((835, 900), Image.LANCZOS)
frame = Image.new("RGB", (1600, 900), "#17191C")
frame.paste(upright, (382, 0))
labelled("ecg-boards.jpg", frame, (("MAX30003", 1400, 200, 875, 298), ("Electrode jack", 190, 120, 620, 230),
                                   ("Set to 3.3 V", 180, 640, 665, 718), ("ECG 3 Click", 1400, 760, 910, 855)))
labelled("electrode-back.jpg", photo("electrode-back.jpeg").crop((400, 190, 1300, 740)), (("Conductive silver paint", 250, 70, 370, 250),
         ("Snap stud", 780, 110, 485, 228)))
crop("electrode-front.jpg", photo("electrode-front.jpeg"), (380, 180, 1280, 730), 900)
for name in ("clip", "clip-off", "clip-on"):
    photo(f"{name}.jpeg").save(HERE / f"finger-{name}.jpg", quality=90)
photo("wearable-ok.jpeg").save(HERE / "wearable-screen.jpg", quality=90)

# The dashboard, piece by piece.
screen.crop((0, 553, 1208, 902)).save(HERE / "dashboard-spo2.png", optimize=True)

for name, source, box in (("number-old", "screen-standby", (0, 600, 1208, 970)), ("number-gone", "screen-expired", (0, 600, 1208, 970)),
                          ("driver-killed", "screen-driver-killed", (0, 57, 1900, 1080)), ("supervisor-log", "screen-log", (1220, 604, 1890, 1067)),
                          ("dashboard-motion", "screen-log", (0, 713, 1208, 1040))):
    photo(f"{source}.png").crop(box).save(HERE / f"{name}.png", optimize=True)       # without the browser's own bar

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

def clip(browser, name, video, box, rate=8):
    """A whole clip cropped to the board: WebP for the repository, GIF for pages that need one."""
    page, frames, full = browser.new_page(), [], []
    data = base64.b64encode((SRC / video).read_bytes()).decode()
    page.set_content(f'<video muted preload="auto" src="data:video/mp4;base64,{data}"></video>')
    page.wait_for_function("document.querySelector('video').readyState >= 2")
    length = page.evaluate("() => { const v = document.querySelector('video'); v.pause(); return v.duration; }")
    for i in range(int(length * rate)):
        data = page.evaluate("""async ([t, x, y, w, h]) => {
            const v = document.querySelector('video'), c = document.createElement('canvas');
            await new Promise(done => { v.onseeked = done; v.currentTime = t; });
            c.width = w; c.height = h; c.getContext('2d').drawImage(v, x, y, w, h, 0, 0, w, h);
            return c.toDataURL('image/png'); }""", [i / rate + 0.02, box[0], box[1], box[2] - box[0], box[3] - box[1]])
        frame = Image.open(io.BytesIO(base64.b64decode(data.split(",")[1]))).convert("RGB")
        full.append(frame)
        if frames:                                               # camera noise stays out: only real changes are redrawn
            change = ImageChops.difference(frame, frames[-1]).convert("L").filter(ImageFilter.MaxFilter(5)).point(lambda v: 255 * (v > 26))
            frame = Image.composite(frame, frames[-1], change)
        frames.append(frame)
    full[0].save(HERE / f"{name}.webp", save_all=True, append_images=full[1:], duration=1000 // rate, loop=0, quality=72, method=6)
    palette = frames[len(frames) // 8].quantize(255)
    frames = [f.quantize(palette=palette, dither=Image.Dither.NONE) for f in frames]
    frames[0].save(HERE / f"{name}.gif", save_all=True, append_images=frames[1:], duration=1000 // rate, loop=0, optimize=True)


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
        clip(b, "ecg-board", "ecg.mp4", (130, 60, 730, 440))
        clip(b, "spo2-board", "spo2.mp4", (0, 80, 600, 460))
        b.close()
    print(len(jobs), "drawn", file=sys.stderr)
