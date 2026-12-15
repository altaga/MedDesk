"""Draws the images of the priority inheritance codelab into docs/images/codelab/.

    python -B docs/images/source/codelab.py      # needs: pip install playwright (uses the installed Chrome or Edge)

Priorities and timings come from docs/codelab/run.sh. Results and terminal text are the output of the codelab
programs on a Raspberry Pi 5 with QNX 8.0, copied verbatim: runs 1-3 from the first version of the codelab,
run 4 and the exercises from 2026-12-15, following docs/codelab/README.md step by step.
"""
from html import escape
from math import log10
from pathlib import Path

from diagrams import ACCENT, DRAWN, FONT, INK, LINE, MONO, MUTED, PAPER, TINT, WARM, Canvas, heading

OUT = Path(__file__).parent.parent / "codelab"


def cast():
    c = Canvas(1280, 560, "Who runs first", "Priorities in the experiment. run.sh 40, client 30, io-sock about 21, "
               "load 20, server 10, your SSH shell 10.")
    heading(c, "The cast, by priority", "On QNX the higher number runs first. A thread runs only when nothing above "
                                        "it is ready on that CPU.")
    rows = [(40, "run.sh", "starts and stops everything, so it must stay above the load", MUTED, False),
            (30, "codelab_client", "the urgent caller: one request every millisecond", ACCENT, True),
            (21, "io-sock", "the network stack, a process like any other (about 21)", MUTED, False),
            (20, "codelab_load", "two busy threads per CPU, for 15 seconds", WARM, True),
            (10, "codelab_server", "the helper that has to answer", INK, True),
            (10, "your SSH shell", "freezes while the load runs: expected", MUTED, False)]
    x0, y0, step = 60, 122, 64
    for i, (prio, name, note, color, main) in enumerate(rows):
        y = y0 + i * step
        c.rect(x0, y, 1160, 52, TINT if main else "#FFFFFF", color if main else LINE, 6, 2 if main else 1.5)
        c.text(x0 + 46, y + 35, str(prio), 26, color, 700, "middle", True)
        c.text(x0 + 110, y + 34, name, 20, color if main else INK, 600, "start", True)
        c.text(x0 + 420, y + 33, note, 17, MUTED)
    c.text(40, 540, "The trap: the client (30) needs an answer from the server (10), and the load (20) sits between them.",
           17, INK, 600)
    return c.save("codelab/cast")


def timeline():
    c = Canvas(1280, 420, "What run.sh does", "Server starts at 0 s, client connects at 1 s and measures from 3 s to "
               "11 s, load runs from 2 s to 17 s, server stopped at 20 s.")
    heading(c, "One round of run.sh, second by second", "It runs this twice: once over messages, once over the socket.")
    x0, x1, t1 = 240, 1220, 20
    px = lambda t: x0 + t / t1 * (x1 - x0)
    lanes = [("codelab_server  10", [(0, 20, LINE, "waiting for requests")]),
             ("codelab_client  30", [(1, 3, LINE, "connected"), (3, 11, ACCENT, "calls for 8 s, keeps the slowest")]),
             ("codelab_load    20", [(2, 17, WARM, "every CPU busy for 15 s")])]
    for i, (name, bars) in enumerate(lanes):
        y = 140 + i * 68
        c.text(x0 - 20, y + 25, name, 17, INK, 600, "end", True)
        for a, b, color, label in bars:
            c.rect(px(a), y, px(b) - px(a), 38, color, color, 5)
            c.text(px(a) + 12, y + 25, label, 15, "#FFFFFF" if color != LINE else INK, 600)
    for t in range(0, t1 + 1, 2):
        c.line([(px(t), 342), (px(t), 352)], INK, 2, arrow=False)
        c.text(px(t), 374, f"{t} s", 15, MUTED, 400, "middle")
    c.line([(px(0), 342), (px(t1), 342)], INK, 2, arrow=False)
    c.text(40, 404, "The whole measurement happens while the load runs: the client never gets an idle CPU for free.",
           16, MUTED)
    return c.save("codelab/timeline")


def doors():
    c = Canvas(1280, 560, "Two doors", "Message: the kernel runs the server at the client's priority until it replies. "
               "Socket: the server stays at 10 and waits for the load to end.")
    heading(c, "Same request, two doors", "What the kernel knows decides who runs.")
    for k, (title, color, steps, verdict) in enumerate((
            ("MsgSend: the message door", ACCENT,
             ["client (30) calls MsgSend() and blocks",
              "the kernel knows which server thread must answer",
              "that thread runs at 30: above the load",
              "MsgReply() unblocks the client",
              "the server goes back to 10"],
             "slowest call: 0.008 ms"),
            ("write() + read(): the socket door", WARM,
             ["client (30) writes one byte and blocks in read()",
              "the byte waits in a buffer; no thread is named",
              "the server stays at 10: below the load",
              "it runs only when the load ends",
              "then it answers"],
             "slowest call: 13.4 s"))):
        x = 60 + k * 600
        c.rect(x, 110, 560, 400, "#FFFFFF", color, 8, 2)
        c.text(x + 24, 150, title, 21, color, 700)
        for i, s in enumerate(steps):
            y = 196 + i * 54
            c.add(f'<circle cx="{x + 38}" cy="{y - 6}" r="14" fill="{color}"/>')
            c.text(x + 38, y - 1, str(i + 1), 15, "#FFFFFF", 700, "middle")
            c.text(x + 66, y, s, 17, INK)
        c.rect(x + 24, 452, 512, 40, TINT, TINT, 6)
        c.text(x + 40, 478, verdict, 18, color, 700, "start", True)
    return c.save("codelab/doors")


def results():
    rows = [("Run 1", 0.009, 13332), ("Run 2", 0.007, 13119), ("Run 3", 0.009, 13897), ("Run 4 (this tutorial)", 0.008, 13434)]
    c = Canvas(1280, 520, "Slowest call per run", "Message 0.007 to 0.009 ms; socket 13.1 to 13.9 s. Raspberry Pi 5, "
               "QNX 8.0. Logarithmic scale.")
    heading(c, "Slowest call in each run", "Raspberry Pi 5, QNX 8.0. Logarithmic scale. Teal: message. Orange: socket.")
    x0, x1, lo, hi = 300, 1180, -3, 5
    px = lambda ms: x0 + (log10(ms) - lo) / (hi - lo) * (x1 - x0)
    for e, name in ((-3, "1 µs"), (0, "1 ms"), (3, "1 s"), (5, "100 s")):
        c.line([(px(10 ** e), 110), (px(10 ** e), 440)], LINE, 1, arrow=False)
        c.text(px(10 ** e), 466, name, 15, MUTED, 400, "middle")
    for i, (name, msg, sock) in enumerate(rows):
        y = 140 + i * 80
        c.text(x0 - 24, y + 18, name, 18, INK, 600, "end")
        for j, (v, color, label) in enumerate(((msg, ACCENT, f"{msg * 1000:.0f} µs"), (sock, WARM, f"{sock / 1000:.1f} s"))):
            yy = y + j * 28
            c.line([(x0, yy), (px(v), yy)], color, 4, arrow=False)
            c.add(f'<circle cx="{px(v):.1f}" cy="{yy}" r="8" fill="{color}" stroke="{PAPER}" stroke-width="2"/>')
            c.text(px(v) + 16, yy + 6, label, 16, INK, 600)
    c.text(40, 502, "Message: 4001 calls answered in every run. Socket: 1 call, answered after the load ended.", 16, MUTED)
    return c.save("codelab/results")


TERMINALS = {
    "build": ("Step 3: build", """$ gcc -Wall -Wextra -O2 -o codelab_server server.c -lsocket
$ gcc -Wall -Wextra -O2 -o codelab_client client.c -lsocket
$ gcc -Wall -Wextra -O2 -o codelab_load   load.c
$ ls codelab_*
codelab_client
codelab_load
codelab_server"""),
    "idle": ("Step 4: no load", """$ ./codelab_server &
$ ./codelab_client msg 0 2
msg    calls=1001 worst=0.009 ms
$ ./codelab_client socket 0 2
socket calls=1001 worst=0.054 ms
$ slay codelab_server"""),
    "run": ("Step 5: the experiment", """$ sudo on -p 40 sh run.sh
--- msg: the load starts in 2 s and runs for 15 s
msg    calls=4001 worst=0.008 ms
load    8 threads for 15 s, finished
--- socket: the load starts in 2 s and runs for 15 s
load    8 threads for 15 s, finished
socket calls=1 worst=13433.677 ms"""),
    "fixed": ("Exercise 2: fixed-priority channel", """$ sudo on -p 40 sh run.sh fixed
--- msg (fixed channel): the load starts in 2 s and runs for 15 s
load    8 threads for 15 s, finished
msg    calls=1 worst=13648.729 ms
--- socket (fixed channel): the load starts in 2 s and runs for 15 s
load    8 threads for 15 s, finished
socket calls=1 worst=13543.455 ms"""),
}


def terminal(name, title, text):
    lines = text.split("\n")
    w, lh = 1280, 30
    h = 92 + lh * len(lines) + 30
    rows = []
    for i, s in enumerate(lines):
        y = 112 + i * lh
        if s.startswith("$ "):
            rows.append(f'<text x="40" y="{y}" font-family="{MONO}" font-size="19" fill="#7FD1C9">$ '
                        f'<tspan fill="#F3F6F5">{escape(s[2:])}</tspan></text>')
        else:
            color = "#F2B98A" if ("socket calls=1 " in s or "msg    calls=1 " in s) else "#C9D6D5"
            rows.append(f'<text x="40" y="{y}" font-family="{MONO}" font-size="19" fill="{color}" xml:space="preserve">'
                        f'{escape(s)}</text>')
    svg = (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{w}" height="{h}" role="img" '
           f'aria-label="{escape(title)}: terminal output on the Raspberry Pi 5">'
           f'<rect width="{w}" height="{h}" rx="12" fill="#10262A"/>'
           f'<rect width="{w}" height="52" rx="12" fill="#18363B"/><rect y="40" width="{w}" height="12" fill="#18363B"/>'
           + "".join(f'<circle cx="{30 + 26 * k}" cy="26" r="7" fill="{col}"/>'
                     for k, col in enumerate(("#5E7C7F", "#5E7C7F", "#5E7C7F")))
           + f'<text x="{w / 2}" y="32" text-anchor="middle" font-family="{FONT}" font-size="16" fill="#9DB5B7">'
             f'{escape(title)}  ·  qnxuser@qnxpi, Raspberry Pi 5, QNX 8.0</text>' + "".join(rows) + "</svg>")
    DRAWN[f"codelab/term-{name}"] = svg
    return f"codelab/term-{name}", w, h


def png(made):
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
        for name, w, h in made:
            page = browser.new_page(viewport={"width": w, "height": h}, device_scale_factor=2)
            page.set_content(f'<body style="margin:0;background:transparent">{DRAWN[name]}</body>')
            target = OUT.parent / f"{name}.png"
            page.screenshot(path=str(target), omit_background=True)
            print(target, target.stat().st_size // 1024, "KB")
        browser.close()


if __name__ == "__main__":
    png([cast(), timeline(), doors(), results()] + [terminal(k, *v) for k, v in TERMINALS.items()])
