"""Pictures for docs/story.md, drawn by make.py. Sources are named above each one."""
from math import log10

INK, ACCENT, MUTED, LINE, WARM, TINT, WARMTINT = "#0F2A2E", "#0B6E6C", "#4A6366", "#B9C7C8", "#A8480F", "#E3EFEE", "#F8E9DF"
RED, INFRA = "#C9302C", "#6B4FA0"


def card(c, x, y, w, h, title, lines, fill="#FFFFFF", stroke=LINE):
    c.rect(x, y, w, h, fill, stroke, 8, 2)
    c.text(x + 18, y + 36, title, 22, INK, 600)
    for i, s in enumerate(lines):
        c.text(x + 18, y + 68 + 27 * i, s, 19, MUTED)


# devices/ttgo-ecg/src/main.cpp and ecg_check.h
def ecg_signal(c, heading):
    heading(c, "From copper to one line of text", "What happens to each heartbeat before it leaves the ECG box.")
    for i, (t, ls) in enumerate((("Dry copper", ["three electrodes,", "about 1 mV"]), ("MAX30003", ["keeps 0.5 to 40 Hz,", "128 samples/s"]),
                                 ("ESP32", ["60 Hz notch,", "4 Hz wide"]), ("The check", ["last 5 seconds:", "is this an ECG?"]),
                                 ("USB", ["plain text,", "115200 baud"]))):
        x = 40 + 244 * i
        card(c, x, 110, 204, 130, t, ls, TINT if i == 3 else "#FFFFFF", ACCENT if i == 3 else LINE)
        if i < 4:
            c.line([(x + 204, 175), (x + 242, 175)], INK, 2.5)
    c.line([(874, 240), (874, 290)], ACCENT, 2.5)
    c.rect(40, 292, 1180, 236, "#FFFFFF", ACCENT, 8, 2)
    for i, (t, a, b) in enumerate((("1. Tall beats", "Peaks of at least", "0.08 mV"), ("2. A quiet line", "60 % of the samples stay", "under 15 % of the peak"),
                                   ("3. A steady rhythm", "Longest and shortest gaps", "differ by 35 % at most"))):
        x = 70 + 390 * i
        c.text(x, 332, t, 22, INK, 600)
        d = ("M0 60 h60 l8 -70 l8 84 l6 -14 h70 l8 -70 l8 84 l6 -14 h70 l8 -70 l8 84 l6 -14 h30")
        c.add(f'<g transform="translate({x} 364)"><path d="{d}" fill="none" stroke="{ACCENT}" stroke-width="3" stroke-linejoin="round"/>')
        if i == 0:
            c.add(f'<path d="M50 -10 V60 M42 -10 H58 M42 60 H58" stroke="{WARM}" stroke-width="3" fill="none"/>')
        elif i == 1:
            c.add(f'<rect x="0" y="50" width="300" height="20" fill="{WARM}" opacity=".25"/>')
        else:
            c.add(f'<path d="M68 -6 H252 M68 -12 V0 M160 -12 V0 M252 -12 V0" transform="translate(0 -4)" stroke="{WARM}" stroke-width="3" fill="none"/>')
        c.add("</g>")
        c.text(x, 472, a, 19, MUTED)
        c.text(x, 498, b, 19, MUTED)
    c.text(40, 566, "Three good checks in a row and the heart rate appears. Two bad ones and it is gone.", 21, INK, 600)


# devices/ttgo-spo2/src/main.cpp, compute()
def spo2_light(c, heading):
    heading(c, "Two colours, one finger", "Oxygen changes how much red light blood absorbs. Infrared is the reference.")
    c.add('<path d="M60 270 H330 a75 75 0 0 1 0 150 H60 Z" fill="#F3C9A8" stroke="#B8692B" stroke-width="3"/>')
    c.text(80, 350, "Finger", 22, "#5A2F0C", 600)
    c.rect(190, 450, 210, 64, "#26323F", "#10161D", 8, 2)
    c.text(295, 490, "MAX30100", 21, "#FFFFFF", 600, "middle")
    for x, color, n in ((225, RED, "red"), (265, INFRA, "infrared")):
        c.add(f'<path d="M{x} 450 Q{x + 8} 330 {x + 100} 448" fill="none" stroke="{color}" stroke-width="6" stroke-linecap="round"/>')
    c.text(60, 160, "Both lights go in,", 21, MUTED)
    c.text(60, 188, "a little comes back.", 21, MUTED)
    for i, (n, color, amp, y) in enumerate((("Infrared", INFRA, 34, 190), ("Red", RED, 17, 330))):
        c.text(500, y - 48, n, 21, color, 600)
        d = "M500 %d" % y + "".join(f" l14 {-amp} l8 {amp * .35:.1f} l6 {-amp * .3:.1f} l28 {amp * .95:.1f}" for _ in range(5))
        c.add(f'<path d="{d}" fill="none" stroke="{color}" stroke-width="4" stroke-linejoin="round"/>')
        c.line([(500, y + 34), (780, y + 34)], LINE, 2, arrow=False)
    c.text(500, 420, "Compare the size of each pulse", 19, MUTED)
    c.text(500, 446, "with the steady light under it.", 19, MUTED)
    c.line([(800, 260), (868, 260)], INK, 2.5)
    card(c, 880, 150, 350, 220, "The ratio", ["R = red pulse / red light", "  ÷ infrared pulse / infrared light", "", "SpO₂ = 110 − 25 × R"], TINT, ACCENT)
    c.text(880, 410, "A textbook line, not a calibration.", 20, WARM, 600)
    c.text(880, 438, "Good for a prototype, not for a patient.", 19, MUTED)
    c.text(40, 566, "Drawing only: the curves are not measurements.", 18, MUTED)


# docs/decisions/0010-instrument-states.md
def states(c, heading):
    heading(c, "Say what is wrong, in words", "Every instrument reports one of these. Each one asks for something different.")
    rows = (("No device", "The board is not talking", "Check the USB cable or the Wi-Fi", WARM),
            ("No sensor", "The board is fine, its chip does not answer", "Check the wires inside the box", WARM),
            ("No cable", "The ECG cable is unplugged", "Plug it in", WARM),
            ("Standby", "Everything works and nobody is connected", "Put it on", MUTED),
            ("Bad signal", "Something is there, but it cannot be read", "Adjust the sensor", WARM),
            ("OK", "A signal that can be read", "Nothing, it is working", ACCENT))
    c.text(330, 124, "What it means", 19, MUTED, 600)
    c.text(830, 124, "What to do", 19, MUTED, 600)
    for i, (n, m, d, color) in enumerate(rows):
        y = 140 + 66 * i
        c.rect(40, y, 1200, 56, "#FFFFFF", LINE, 8, 1.5)
        c.add(f'<circle cx="70" cy="{y + 28}" r="9" fill="{color}"/>')
        c.text(94, y + 36, n, 22, INK, 600)
        c.text(330, y + 35, m, 20)
        c.text(830, y + 35, d, 20)


# docs/benchmarks.md, "What measuring found"; services/supervisor/supervisor.c
def fixed_priority(c, heading):
    heading(c, "The inheritance that bit us", "The web page asks the supervisor for news ten times a second, while a heavy load runs.")
    for k, (title, dip, note, color) in enumerate((("Before", True, "It falls under the load, gets behind and kills healthy services", WARM),
                                                   ("After: _NTO_CHF_FIXED_PRIORITY", False, "It answers the same question and stays at 40", ACCENT))):
        y = 120 + 250 * k
        c.text(40, y + 22, title, 22, color, 600)
        c.rect(300, y + 110, 900, 44, WARMTINT, WARMTINT, 0, 1)
        c.text(1188, y + 139, "CPU load", 19, WARM, 600, "end")
        c.text(284, y + 62, "supervisor, 40", 19, INK, 400, "end")
        c.text(284, y + 191, "web gateway", 19, INK, 400, "end")
        c.line([(300, y + 185), (1200, y + 185)], LINE, 2, "6 6", False)
        path = "M300 %d" % (y + 55)
        for x in (420, 680, 940):
            c.line([(x, y + 182), (x, y + 66)], MUTED, 2, "4 4")
            path += f" H{x} V{y + 185} H{x + 130} V{y + 55}" if dip else ""
        c.add(f'<path d="{path} H1200" fill="none" stroke="{color}" stroke-width="6" stroke-linejoin="round"/>')
        c.text(300, y + 222, note, 20, INK, 600)
    c.text(40, 618, "Drawing of the mechanism. Measured effect: 4 healthy services killed before, none seen after.", 18, MUTED)


# services/supervisor/supervisor.c; docs/benchmarks.md
def kill_freeze(c, heading):
    heading(c, "Two ways to die", "A crash is easy to notice. A hang looks alive.")
    for k, (n, sub, steps) in enumerate((
            ("Kill", "a crash", ((330, "The process ends", "SIGKILL", WARM), (640, "The kernel tells us", "at once", INK), (950, "New process", "in under 2 ms", ACCENT))),
            ("Freeze", "a hang", ((330, "The process stops", "still in the list", WARM), (640, "No heartbeat", "for 2 seconds", INK), (950, "Killed, then replaced", "same path as above", ACCENT))))):
        y = 120 + 190 * k
        c.text(40, y + 60, n, 30, INK, 700)
        c.text(40, y + 90, sub, 20, MUTED)
        for i, (x, t, s, color) in enumerate(steps):
            x = x - 110
            c.rect(x, y + 10, 270, 100, "#FFFFFF", color, 8, 2.5)
            c.text(x + 135, y + 52, t, 21, INK, 600, "middle")
            c.text(x + 135, y + 84, s, 19, MUTED, 400, "middle")
            if i < 2:
                c.line([(x + 270, y + 60), (x + 308, y + 60)], INK, 2.5)
    c.text(40, 480, "After both: the board is opened again, and the readings return.", 21, INK, 600)


# docs/research/qnx-linux-comparison.md, section 4
def restarts(c, heading):
    heading(c, "Linux is usually faster. QNX was steadier.", "Restarting a killed adapter, 400 kills per row, same Raspberry Pi 5. Logarithmic scale.")
    x0, x1, lo, hi = 420, 1180, -0.5, 3.1
    px = lambda ms: x0 + (log10(ms) - lo) / (hi - lo) * (x1 - x0)
    for v, n in ((1, "1 ms"), (10, "10 ms"), (100, "100 ms"), (1000, "1 s")):
        c.line([(px(v), 150), (px(v), 490)], LINE, 1.5, arrow=False)
        c.text(px(v), 518, n, 19, MUTED, 400, "middle")
    rows = (("Idle", 1.89, 2.26, 0.60, 0.73), ("Load at priority 10", 2.28, 3.39, 0.59, 49.5), ("Load at priority 20", 2.26, 3.24, 0.59, 854))
    c.text(40, 122, "Hollow: typical. Solid: worst.", 19, MUTED)
    for i, (n, qm, qw, lm, lw) in enumerate(rows):
        y = 180 + 112 * i
        c.text(40, y + 30, n, 23, INK, 600)
        for dy, os, m, w, color in ((0, "QNX", qm, qw, ACCENT), (46, "Linux", lm, lw, WARM)):
            c.text(x0 - 30, y + dy + 7, os, 20, INK, 400, "end")
            c.line([(px(m), y + dy), (px(w), y + dy)], color, 4, arrow=False)
            c.add(f'<circle cx="{px(m):.1f}" cy="{y + dy}" r="8" fill="#F7F9F8" stroke="{color}" stroke-width="3"/>')
            c.add(f'<circle cx="{px(w):.1f}" cy="{y + dy}" r="9" fill="{color}"/>')
            right = px(w) < 1050
            c.text(px(w) + (20 if right else -20), y + dy + (7 if right else -14), f"{w:g} ms", 20, INK, 600, "start" if right else "end")
    c.text(40, 564, "Linux without the real-time patch. 4 of its 800 restarts under load took more than 5 ms; none of QNX's did.", 18, MUTED)


# docs/decisions/0007-*.md
def web_path(c, heading):
    heading(c, "The web introduces them, then steps aside", "How the readings reach a browser outside the room.")
    card(c, 40, 330, 300, 130, "Raspberry Pi 5", ["QNX 8.0", "no open web server"], TINT, ACCENT)
    card(c, 490, 120, 300, 130, "Web service", ["access key", "passes one offer, one answer"])
    card(c, 940, 330, 300, 130, "Browser", ["the same dashboard", "three viewers at most"])
    c.line([(190, 330), (190, 185), (488, 185)], MUTED, 2.5, "7 6")
    c.line([(1090, 330), (1090, 185), (792, 185)], MUTED, 2.5, "7 6")
    c.text(206, 172, "asks, signed, every 10 s", 18, MUTED)
    c.text(1074, 172, "leaves an offer", 18, MUTED, 400, "end")
    c.line([(340, 395), (938, 395)], ACCENT, 6)
    c.text(640, 378, "Readings: direct and encrypted (WebRTC)", 20, ACCENT, 600, "middle")
    c.text(640, 428, "nothing is stored on the web", 19, MUTED, 400, "middle")


# docs/decisions/0006-signed-ota.md
def signed_update(c, heading):
    heading(c, "A new firmware has to prove itself twice", "First its signature. Then that it can still do its job.")
    steps = (("Build PC", ["signs it. The key", "never leaves"], "#FFFFFF", LINE), ("Raspberry Pi", ["only carries it"], "#FFFFFF", LINE),
             ("Board", ["checks signature", "and version, then", "writes"], TINT, ACCENT), ("On trial", ["starts the new one", "and tries to report"], TINT, ACCENT))
    for i, (t, ls, f, s) in enumerate(steps):
        x = 40 + 305 * i
        card(c, x, 120, 262, 150, t, ls, f, s)
        if i < 3:
            c.line([(x + 262, 195), (x + 303, 195)], INK, 2.5)
    c.line([(1040, 270), (1040, 330)], ACCENT, 3)
    c.line([(1180, 270), (1180, 300), (1200, 300), (1200, 420), (1172, 420)], WARM, 3)
    c.rect(790, 332, 380, 52, TINT, ACCENT, 8, 2)
    c.text(812, 366, "Readings arrive: it stays", 20, INK, 600)
    c.rect(790, 394, 380, 52, WARMTINT, WARM, 8, 2)
    c.text(812, 428, "Nothing arrives: the old one returns", 20, INK, 600)
    c.text(40, 366, "Wrong signature or an older version?", 21, INK, 600)
    c.text(40, 396, "The board refuses before writing anything.", 20, MUTED)


# git log
def diary(c, heading):
    heading(c, "Twelve days", "Taken from the commit history of the repository.")
    days = (("2 Dec", "First services, and", "QNX against Linux"), ("3 Dec", "Dashboard, kill buttons,", "300 kills measured"),
            ("7 Dec", "The wearable joins", "over Wi-Fi"), ("8 Dec", "Real ECG and oximeter,", "web view, updates"),
            ("9 Dec", "The USB driver can", "be killed too"), ("13 Dec", "Public repository", "and this story"))
    c.line([(60, 170), (1220, 170)], ACCENT, 5, arrow=False)
    for i, (d, a, b) in enumerate(days):
        x = 60 + 204 * i
        c.add(f'<circle cx="{x + 8}" cy="170" r="11" fill="{ACCENT}" stroke="#F7F9F8" stroke-width="4"/>')
        c.text(x, 136, d, 23, INK, 700)
        c.text(x, 218, a, 17, MUTED)
        c.text(x, 242, b, 17, MUTED)


ALL = (("ecg-signal", ecg_signal, 600, "ECG signal path", "Electrodes, MAX30003 filters, 60 Hz notch, readability check and USB text line."),
       ("spo2-light", spo2_light, 590, "How the pulse oximeter works", "Red and infrared pulses are compared. SpO2 = 110 - 25 R, uncalibrated."),
       ("instrument-states", states, 560, "Instrument states", "No device, no sensor, no cable, standby, bad signal, OK, with what to do in each."),
       ("fixed-priority", fixed_priority, 644, "Fixed priority supervisor", "Without the fixed priority flag the supervisor drops to its caller's priority."),
       ("kill-freeze", kill_freeze, 510, "Kill and freeze", "A killed process is reported by the kernel. A frozen one is found after 2 s without heartbeat."),
       ("restart-linux-qnx", restarts, 594, "Adapter restart on QNX and Linux", "QNX worst 3.39 ms. Linux median 0.6 ms, worst 854 ms under load."),
       ("web-path", web_path, 490, "Web view", "The web service only exchanges the connection offer. Readings travel directly by WebRTC."),
       ("signed-update", signed_update, 480, "Signed update", "Signed on the build PC, checked by the board, confirmed only after readings arrive."),
       ("diary", diary, 280, "Build diary", "From 2 to 13 December 2026, from the commit history."))


def draw(Canvas, heading):
    made = []
    for name, f, h, title, desc in ALL:
        c = Canvas(1280, h, title, desc)
        f(c, heading)
        made.append(c.save(name))
    return made
