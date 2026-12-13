"""Breadboard-style wiring pictures, drawn by make.py.

Pins come from devices/ttgo-ecg/src/main.cpp and devices/ttgo-spo2/src/main.cpp. The TTGO is seen from its screen side with
the USB connector up. The ECG click and the TTGO share one scale: header pitch, 26 px, is 2.54 mm.
"""
P = 26
# Screen side, USB up, from top to bottom.
TTGO_L = "GND 5V 3V3 GND RX TX RST 0 22 19 23 18 5 15 2 4 17 16".split()
TTGO_R = "GND 5V 3V3 36 37 38 39 34 35 32 33 25 26 27 14 12 13 21".split()
# ECG 3 Click (mikroBUS), jack down, from top to bottom.
CLICK_R = "GND 3V3 SDI SDO SCK CS NC NC".split()
CLICK_L = "GND 5V NC NC NC NC INT CLK".split()
RED, BLACK, YELLOW, GREEN, BLUE, ORANGE, PURPLE = (
    "#D62828", "#2B2B2B", "#F2B705", "#2E9E4F", "#1F6FD1", "#EF7A1A", "#8A3FC7")
PCB, GOLD, METAL = "#1E7A4C", "#E2B548", "#C9CED1"


def shade(color, k=0.62):
    return "#" + "".join(f"{int(int(color[i:i + 2], 16) * k):02X}" for i in (1, 3, 5))


def wire(c, pts, color, width=6, r=14):
    d = f"M{pts[0][0]} {pts[0][1]}"
    for (ax, ay), (bx, by), (cx, cy) in zip(pts, pts[1:], pts[2:]):
        la, lc = abs(bx - ax) + abs(by - ay), abs(cx - bx) + abs(cy - by)
        q = min(r, la / 2, lc / 2)
        d += (f" L{bx - (bx - ax) / la * q:.1f} {by - (by - ay) / la * q:.1f}"
              f" Q{bx} {by} {bx + (cx - bx) / lc * q:.1f} {by + (cy - by) / lc * q:.1f}")
    d += f" L{pts[-1][0]} {pts[-1][1]}"
    for s, w in ((shade(color), width + 3), (color, width)):
        c.add(f'<path d="{d}" fill="none" stroke="{s}" stroke-width="{w}" stroke-linecap="round"/>')


def pads(c, x, y, names, used, side, ink="#FFFFFF"):
    """A header column. Returns {row: (x, y)}."""
    at = {}
    for i, name in enumerate(names):
        yy = y + P * i
        at[i] = (x, yy)
        c.add(f'<circle cx="{x}" cy="{yy}" r="9" fill="{GOLD}"/><circle cx="{x}" cy="{yy}" r="4.5" fill="#3A3A3A"/>')
        on = i in used
        c.add(f'<g opacity="{1 if on else 0.55}">')
        c.text(x + (16 if side == "l" else -16), yy + 5, name, 15 if on else 13, ink, 700 if on else 400,
               "start" if side == "l" else "end", True)
        c.add("</g>")
    return at


def ttgo(c, x, y, used_l, used_r, trace, value):
    c.rect(x, y, 261, 512, "#1B1D1F", "#000000", 10, 2)
    c.rect(x + 98, y - 12, 65, 48, METAL, "#8D9498", 4, 2)                      # micro USB
    for bx in (63, 170):
        c.rect(x + bx, y + 8, 28, 22, "#E9E5D8", "#8D9498", 3, 1)               # buttons
    left = pads(c, x + 14, y + 35, TTGO_L, used_l, "l")
    right = pads(c, x + 247, y + 35, TTGO_R, used_r, "r")
    c.rect(x + 66, y + 128, 129, 278, "#0A0D12", "#3C4248", 4, 2)               # screen, read with the USB to the left
    c.add(f'<g transform="translate({x + 182} {y + 142}) rotate(90)">')
    c.text(4, 14, "MedDesk", 16, "#DDF3FF", 700)
    c.text(4, 40, value, 22, "#DDF3FF", 700, mono=True)
    c.add(f'<path d="{trace}" transform="translate(4 98)" fill="none" stroke="#DDF3FF" stroke-width="3" '
          f'stroke-linejoin="round"/></g>')
    c.rect(x + 66, y + 424, 129, 62, "#2A2D30", "#3C4248", 4, 1)
    c.text(x + 130, y + 449, "TTGO LoRa32", 15, "#FFFFFF", 600, "middle")
    c.text(x + 130, y + 471, "V1, ESP32", 14, "#C7CDD0", 400, "middle")
    return left, right, (x + 130, y - 12)


def chip(c, x, y, w, h, name=""):
    for i in range(6):
        yy = y + h * (i + 0.5) / 6 - 2
        c.add(f'<rect x="{x - 6}" y="{yy:.1f}" width="{w + 12}" height="4" fill="{METAL}"/>')
    c.rect(x, y, w, h, "#202326", "#000000", 3, 1)
    if name:
        c.text(x + w / 2, y + h / 2 + 5, name, 13, "#FFFFFF", 600, "middle")


def ecg_set(c):
    """ECG 3 Click, TTGO, wires and electrodes. Returns where the USB cable starts."""
    x, y = 50, 60
    c.add(f'<path d="M{x + 22} {y} H{x + 250} a10 10 0 0 1 10 10 V{y + 575} a10 10 0 0 1 -10 10 H{x + 10} '
          f'a10 10 0 0 1 -10 -10 V{y + 22} Z" fill="{PCB}" stroke="{shade(PCB)}" stroke-width="2"/>')
    cr = pads(c, x + 246, y + 40, CLICK_R, range(6), "r")
    cl = pads(c, x + 14, y + 40, CLICK_L, (6,), "l")
    c.text(x + 130, y + 24, "ECG 3 Click", 18, "#FFFFFF", 700, "middle")
    c.rect(x + 92, y + 226, 76, 22, "#FFFFFF", "#FFFFFF", 2, 1)
    c.rect(x + 95, y + 229, 34, 16, "#202326", "#202326", 2, 1)
    c.text(x + 130, y + 268, "PWR SEL: 3V3", 13, "#FFFFFF", 600, "middle")
    chip(c, x + 40, y + 310, 62, 62)
    chip(c, x + 34, y + 420, 84, 74, "MAX30003")
    jx = x + 196
    c.rect(jx - 34, y + 410, 68, 150, "#17191B", "#000000", 4, 2)
    c.rect(jx - 24, y + 555, 48, 34, METAL, "#8D9498", 4, 2)
    tl, tr, usb = ttgo(c, 520, 90, (0, 2, 8, 9, 10, 12), (7,),
                       "M0 0 H40 l6 -6 l6 6 h10 l5 8 l8 -44 l8 48 l5 -12 h14 q10 -14 20 0 H150 l6 -6 l6 6 h10 l5 8 l8 -44 "
                       "l8 48 l5 -12 h14 q10 -14 20 0 h12", "HR bpm")
    # The electrode cable first, so that the interrupt wire passes over it.
    ey = 800
    for k, (ex, color) in enumerate(((330, RED), (470, YELLOW), (610, GREEN))):
        wire(c, [(jx + (k - 1) * 8, y + 589), (jx + (k - 1) * 8, 755 - k * 14), (ex, 755 - k * 14), (ex, ey - 24)], "#A9AFB2", 5)
        c.rect(ex - 62, ey - 6, 124, 44, "#F4F2EC", "#C9C5BA", 8, 2)
        c.rect(ex - 24, ey - 10, 48, 52, "#C97B52", "#8F5232", 6, 2)
        c.rect(ex - 9, ey - 34, 18, 28, color, shade(color), 4, 2)
    c.text(700, ey + 22, "Dry copper electrodes", 16, "#4A6366")
    for a, b, ch, color in ((0, 0, 490, BLACK), (1, 2, 465, RED), (5, 12, 365, ORANGE), (2, 10, 440, BLUE),
                            (3, 9, 415, GREEN), (4, 8, 390, YELLOW)):
        (ax, ay), (bx, by) = cr[a], tl[b]
        wire(c, [(ax, ay), (ch, ay), (ch, by), (bx, by)], color)
    (ax, ay), (bx, by) = cl[6], tr[7]
    wire(c, [(ax, ay), (20, ay), (20, 690), (830, 690), (830, by), (bx, by)], PURPLE)
    return usb


def spo2_set(c):
    c.rect(20, 190, 300, 220, "#F0A35E", "#B8692B", 26, 3)                       # printed finger clip
    c.text(170, 222, "Finger clip", 16, "#5A2F0C", 600, "middle")
    c.rect(60, 240, 236, 130, "#26323F", "#10161D", 8, 2)
    c.rect(96, 278, 74, 46, "#111111", "#4B5560", 4, 2)
    c.add('<circle cx="114" cy="301" r="9" fill="#E5383B"/><rect x="134" y="288" width="26" height="26" fill="#5C4A7A"/>')
    c.text(133, 352, "MAX30100", 15, "#FFFFFF", 600, "middle")
    m = pads(c, 282, 262, ["VIN", "GND", "SCL", "SDA"], range(4), "r")
    tl, _, usb = ttgo(c, 520, 90, (2, 3, 8, 10), (),
                      "M0 0 l14 -34 l8 12 l6 -12 l20 34 l14 -38 l8 12 l6 -12 l20 34 l14 -36 l8 12 l6 -12 l20 34 l14 -38 l8 12 "
                      "l6 -12 l20 34 l14 -36 l8 12 l6 -12 l12 20", "SpO₂ %")
    for a, b, ch, color in ((0, 2, 415, RED), (1, 3, 450, BLACK), (2, 8, 450, YELLOW), (3, 10, 415, BLUE)):
        (ax, ay), (bx, by) = m[a], tl[b]
        wire(c, [(ax, ay), (ch, ay), (ch, by), (bx, by)], color)
    return usb


def raspberry(c, x, y):
    """Seen with the USB ports to the left. Simplified, not to the scale of the other boards. Returns two USB ports."""
    c.rect(x, y, 350, 232, "#1F8A50", shade("#1F8A50"), 14, 2)
    c.rect(x - 14, y + 18, 76, 54, METAL, "#8D9498", 3, 2)
    c.text(x + 24, y + 50, "LAN", 13, "#3A3A3A", 600, "middle")
    ports = []
    for yy in (88, 154):
        c.rect(x - 18, y + yy, 72, 52, METAL, "#8D9498", 3, 2)
        c.rect(x - 14, y + yy + 8, 12, 36, "#1F6FD1" if yy == 88 else "#26323F", "#26323F", 1, 1)
        c.text(x + 26, y + yy + 31, "USB", 13, "#3A3A3A", 600, "middle")
        ports.append((x - 18, y + yy + 26))
    c.rect(x + 78, y + 202, 224, 22, "#202326", "#000000", 2, 1)
    for i in range(20):
        for j in (0, 1):
            c.add(f'<rect x="{x + 83 + 11 * i}" y="{y + 205 + 10 * j}" width="5" height="5" fill="{GOLD}"/>')
    c.rect(x + 196, y + 74, 72, 72, METAL, "#8D9498", 4, 2)
    c.rect(x + 106, y + 84, 54, 54, "#202326", "#000000", 3, 1)
    c.text(x + 206, y + 38, "Raspberry Pi 5, QNX 8.0", 17, "#FFFFFF", 700, "middle")
    c.text(x + 206, y + 58, "devc-serusb, 115200 baud", 13, "#E4F3EA", 400, "middle")
    return ports


def usb_cable(c, a, b, top, turn):
    c.rect(a[0] - 22, a[1] - 34, 44, 38, "#ECEFF0", "#A9AFB2", 5, 2)
    wire(c, [(a[0], a[1] - 34), (a[0], top), (turn, top), (turn, b[1]), (b[0] - 30, b[1])], "#DADFE1", 9, 22)
    c.rect(b[0] - 40, b[1] - 17, 42, 34, "#ECEFF0", "#A9AFB2", 4, 2)


def core2(c, x, y):
    c.rect(x, y, 190, 190, "#F07A1C", shade("#F07A1C"), 22, 3)
    c.rect(x + 12, y + 12, 166, 166, "#101214", "#000000", 14, 2)
    c.rect(x + 24, y + 26, 142, 108, "#1C2226", "#1C2226", 3, 1)
    c.text(x + 34, y + 46, "MedDesk", 14, "#FFFFFF", 700)
    for i, (n, color) in enumerate((("X", "#FF8A5B"), ("Y", "#3EE0C5"), ("Z", "#E8D44D"))):
        yy = y + 70 + 24 * i
        c.text(x + 34, yy + 5, n, 14, color, 700, mono=True)
        c.add(f'<path d="M{x + 54} {yy} q12 -9 24 0 t24 0 t24 0 t24 0" fill="none" stroke="{color}" stroke-width="2.5"/>')
    for i in range(3):
        c.add(f'<circle cx="{x + 48 + 47 * i}" cy="{y + 156}" r="6" fill="none" stroke="#B5523B" stroke-width="2"/>')


def legend(c, x, y, rows, left):
    c.text(x + 44, y, left, 15, "#4A6366", 600)
    c.text(x + 170, y, "TTGO", 15, "#4A6366", 600)
    for i, (color, a, b, note) in enumerate(rows):
        yy = y + 30 + 30 * i
        wire(c, [(x, yy - 5), (x + 28, yy - 5)], color)
        c.text(x + 44, yy, a, 17, mono=True)
        c.text(x + 170, yy, b, 17, mono=True)
        c.text(x + 260, yy, note, 15, "#4A6366")


def draw(Canvas, heading, warm):
    made = []

    c = Canvas(1280, 1000, "ECG board wiring", "ECG 3 Click to TTGO LoRa32 V1: GND to GND, 3V3 to 3V3, SDI to GPIO23, "
               "SDO to GPIO19, SCK to GPIO22, CS to GPIO5, INT to GPIO34. The TTGO goes to the Raspberry Pi 5 by USB.")
    heading(c, "ECG board, wire by wire", "TTGO seen from the screen side, USB up. The click is turned with its jack down.")
    c.add('<g transform="translate(20 110)">')
    ux, uy = ecg_set(c)
    c.add("</g>")
    usb_cable(c, (ux + 20, uy + 110), raspberry(c, 915, 190)[0], 116, 868)
    legend(c, 890, 510, ((RED, "3V3", "3V3", "power, not 5 V"), (BLACK, "GND", "GND", ""), (YELLOW, "SCK", "GPIO22", "SPI clock"),
           (BLUE, "SDI", "GPIO23", "to the chip"), (GREEN, "SDO", "GPIO19", "from the chip"), (ORANGE, "CS", "GPIO5", "chip select"),
           (PURPLE, "INT", "GPIO34", "data ready")), "Click")
    c.text(40, 980, "Prototype only: not a medical device.", 16, warm, 600)
    made.append(c.save("wiring-ecg"))

    c = Canvas(1280, 760, "SpO2 board wiring", "MAX30100 module to TTGO LoRa32 V1: VIN to 3V3, GND to GND, SCL to GPIO22, "
               "SDA to GPIO23. The TTGO goes to the Raspberry Pi 5 by USB.")
    heading(c, "SpO₂ board, wire by wire", "TTGO seen from the screen side, USB up. Go by the names: the order of the pads changes between MAX30100 modules.")
    c.add('<g transform="translate(20 110)">')
    ux, uy = spo2_set(c)
    c.add("</g>")
    usb_cable(c, (ux + 20, uy + 110), raspberry(c, 915, 190)[1], 116, 838)
    legend(c, 890, 510, ((RED, "VIN", "3V3", "power"), (BLACK, "GND", "GND", ""), (YELLOW, "SCL", "GPIO22", "I²C clock"),
           (BLUE, "SDA", "GPIO23", "I²C data")), "Module")
    made.append(c.save("wiring-spo2"))

    c = Canvas(1280, 1044, "The whole set", "An ECG 3 Click and a MAX30100, each on its own TTGO LoRa32 V1, connect to a Raspberry "
               "Pi 5 by USB. An M5Stack Core2 connects over Wi-Fi.")
    heading(c, "The whole set", "Two wired instruments by USB, one wearable by Wi-Fi, and one Raspberry Pi 5 running QNX 8.0.")
    k = 0.6
    ports = raspberry(c, 850, 330)
    c.add(f'<g transform="translate(30 110) scale({k})">')
    ecg = ecg_set(c)
    c.add(f'</g><g transform="translate(30 620) scale({k})">')
    ox = spo2_set(c)
    c.add("</g>")
    usb_cable(c, (30 + k * ecg[0], 110 + k * ecg[1]), ports[0], 108, 720)
    usb_cable(c, (30 + k * ox[0], 620 + k * ox[1]), ports[1], 628, 720)
    core2(c, 930, 730)
    for i in range(3):
        r = 18 + 16 * i
        c.add(f'<path d="M{1025 - r} {690 - r * 0.55:.0f} Q1025 {690 - r * 1.5:.0f} {1025 + r} {690 - r * 0.55:.0f}" fill="none" '
              f'stroke="#0B6E6C" stroke-width="5" stroke-linecap="round"/>')
    c.add('<circle cx="1025" cy="692" r="6" fill="#0B6E6C"/>')
    c.text(1092, 672, "Wi-Fi, MQTT", 17, weight=600)
    c.text(1140, 800, "M5Stack Core2", 17, weight=600)
    c.text(1140, 824, "for AWS", 17, weight=600)
    c.text(1140, 850, "worn on the arm", 15, "#4A6366")
    c.text(600, 260, "ECG", 22, weight=700)
    c.text(600, 770, "SpO₂", 22, weight=700)
    c.text(40, 1022, "Prototype only: not a medical device.",
           15, warm, 600)
    made.append(c.save("connection"))
    return made
