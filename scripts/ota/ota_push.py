"""Sends a signed firmware package to a device. Runs on the gateway (Python standard library only).

    python3 ota_push.py <target | auto> <package.mdota> [--no-confirm]

The package says which device it is for:
  m5core2-accel   over Wi-Fi; target is an IP address, `auto` takes the instrument connected over MQTT
  ttgo-spo2       over USB serial; target is /dev/serusbN, `auto` takes the port its adapter is reading
  ttgo-ecg        the same

A board on serial keeps a new version only after this tool confirms it, which it does once the board
sends measurements again. --no-confirm skips that, so the board restores the previous version by itself.
This tool holds no key: the device checks the signature and refuses anything else.
"""
import contextlib
import ctypes
import glob
import os
import re
import select
import socket
import subprocess
import sys
import time

OTA_PORT = 3300
MQTT_PORT = 1883
# product -> (name of its adapter, start of the measurement lines it sends)
SERIAL_PRODUCTS = {"ttgo-spo2": ("spo2", b"SpO2="), "ttgo-ecg": ("ecg", b"ecg=ok")}
BLOCK = 1024


def find_device() -> str:
    out = subprocess.run(["netstat", "-an"], capture_output=True, text=True, check=True).stdout
    peers = set(re.findall(rf"\S+[.:]{MQTT_PORT}\s+(\d+\.\d+\.\d+\.\d+)[.:]\d+\s+ESTABLISHED", out))
    if len(peers) != 1:
        sys.exit(f"cannot pick the device automatically ({len(peers)} connected): give its IP address")
    return peers.pop()


def reply(stream) -> str:
    return stream.readline(200).decode(errors="replace").strip() or "no answer"


def load(package: str) -> tuple[str, int, bytes, bytes]:
    with open(package, "rb") as f:
        header = f.readline(512)
        image = f.read()
    fields = header.split()
    if len(fields) != 6 or fields[0] != b"MDOTA1" or int(fields[3]) != len(image):
        sys.exit(f"{package} is not a complete MDOTA1 package")
    return fields[1].decode(), int(fields[2]), header, image


def push(host: str, version: int, header: bytes, image: bytes) -> None:
    print(f"{host}: sending version {version}, {len(image)} bytes")
    with socket.create_connection((host, OTA_PORT), timeout=10) as s:
        s.settimeout(60)
        stream = s.makefile("rb")
        s.sendall(header)
        answer = reply(stream)
        if answer != "READY":
            sys.exit(f"{host}: {answer}")
        try:
            s.sendall(image)
        except OSError:
            pass        # the device stopped reading: its answer says why
        answer = reply(stream)
        if answer != "OK":
            sys.exit(f"{host}: {answer}")
    print(f"{host}: installed, the device is restarting")


class Serial:
    """The serial link at 115200 8N1, raw, set up exactly like the adapter does it."""

    def __init__(self, path: str):
        import termios      # not available on the build PC (Windows)
        self.path = path
        self.pending = b""
        self.fd = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        mode = termios.tcgetattr(self.fd)
        mode[0] = mode[1] = mode[3] = 0
        mode[2] &= ~(termios.CSIZE | termios.PARENB | termios.CSTOPB | termios.HUPCL)
        mode[2] |= termios.CS8 | termios.CREAD | termios.CLOCAL
        mode[4] = mode[5] = termios.B115200
        if sys.platform.startswith("qnx"):
            # QNX IHFLOW | OHFLOW, on by default: the board does not wire CTS, so nothing would leave.
            mode[2] &= ~0x3
        termios.tcsetattr(self.fd, termios.TCSANOW, mode)
        if sys.platform.startswith("qnx") and not lock_owner(port_file(path, "lock")):
            # Nobody has set the lines up (with an adapter on the port they are already high, and setting
            # them again from a second handle restarts the board).
            # DTR and RTS drive the ESP32 auto-reset circuit: with both low it stays in reset.
            lines = ctypes.c_int(0x0033)                                    # _CTL_DTR/RTS, set both
            ctypes.CDLL(None).devctl(self.fd, ctypes.c_int(-2147220716),    # DCMD_CHR_SERCTL
                                     ctypes.byref(lines), ctypes.c_size_t(ctypes.sizeof(lines)), None)

    def flush_input(self) -> None:
        import termios
        termios.tcflush(self.fd, termios.TCIFLUSH)
        self.pending = b""

    def write(self, data: bytes) -> None:
        deadline = time.monotonic() + 10
        while data:
            if time.monotonic() > deadline:
                sys.exit(f"{self.path}: cannot write")
            if select.select([], [self.fd], [], 0.5)[1]:
                data = data[os.write(self.fd, data):]

    def expect(self, prefixes: tuple[bytes, ...], timeout: float) -> bytes | None:
        """Next line starting with one of `prefixes`; other lines (measurements, boot text) are skipped."""
        deadline = time.monotonic() + timeout
        while True:
            while b"\n" in self.pending:
                line, self.pending = self.pending.split(b"\n", 1)
                if line.startswith(prefixes):
                    return line.strip()
            left = deadline - time.monotonic()
            if left <= 0:
                return None
            if select.select([self.fd], [], [], min(left, 0.2))[0]:
                self.pending = (self.pending + os.read(self.fd, 4096))[-8192:]

    def hello(self, product: str, timeout: float) -> tuple[int, str] | None:
        """(version, state) of the board, asking until it answers."""
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            self.write(b"\nMDOTA?\n")
            line = self.expect((b"MDOTA HELLO ",), 1)
            fields = line.decode(errors="replace").split() if line else []
            if len(fields) == 5 and fields[2] == product and fields[3].isdigit():
                return int(fields[3]), fields[4]
        return None


def lock_owner(lock: str) -> str | None:
    """Name of the running adapter that holds this lock."""
    try:
        with open(lock) as f:
            pid, name = f.read().split()
        os.kill(int(pid), 0)
    except PermissionError:
        pass                    # alive, and owned by another user
    except (OSError, ValueError):
        return None
    return name


def port_file(path: str, kind: str) -> str:
    return f"/tmp/meddesk-serial-{os.path.basename(path)}.{kind}"


@contextlib.contextmanager
def borrow(path: str):
    """Opens the port and asks the adapter reading it to let go until we are done."""
    link = Serial(path)         # open first: the port never closes between the adapter and us
    request = port_file(path, "update")
    try:
        with contextlib.suppress(FileNotFoundError):
            os.unlink(request)
        with os.fdopen(os.open(request, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o644), "w") as f:
            f.write(f"{os.getpid()}\n")
        deadline = time.monotonic() + 3
        while lock_owner(port_file(path, "lock")):
            if time.monotonic() > deadline:
                sys.exit(f"{path}: its adapter did not release the port")
            time.sleep(0.1)
        link.flush_input()
        yield link
    finally:
        with contextlib.suppress(OSError):
            os.unlink(request)
        os.close(link.fd)


def find_port(product: str, adapter: str) -> str:
    ports = sorted(glob.glob("/dev/serusb*"))
    for path in ports:
        if lock_owner(port_file(path, "lock")) == adapter:
            return path
    for path in ports:          # its adapter is not reading it: ask the ports nobody holds
        if not lock_owner(port_file(path, "lock")):
            with borrow(path) as link:
                if link.hello(product, 3):
                    return path
    sys.exit(f"no board answering as {product}: give the port")


def push_serial(path: str, product: str, version: int, header: bytes, image: bytes, confirm: bool) -> None:
    measurement = SERIAL_PRODUCTS[product][1]
    with borrow(path) as link:
        running = link.hello(product, 10)
        if not running:
            sys.exit(f"{path}: no board answering as {product} (does its firmware have updates?)")
        print(f"{path}: running version {running[0]} ({running[1]}), sending version {version}, {len(image)} bytes")

        def answer(wanted: bytes, timeout: float) -> None:
            line = link.expect((wanted, b"MDOTA ERR "), timeout)
            if not line or not line.startswith(wanted):
                sys.exit(f"{path}: {line.decode(errors='replace')[6:] if line else 'no answer'}")

        link.write(header)
        answer(b"MDOTA READY", 20)
        for offset in range(0, len(image), BLOCK):
            block = image[offset:offset + BLOCK]
            link.write(block)
            answer(b"MDOTA ACK %d" % (offset + len(block)), 10)
        answer(b"MDOTA OK", 20)
        print(f"{path}: installed, waiting for the board to restart")

        time.sleep(1)
        link.flush_input()
        running = link.hello(product, 30)
        if not running or running[0] != version:
            sys.exit(f"{path}: version {version} did not come up (board reports {running})")
        if not confirm:
            print(f"{path}: not confirming; the board will restore the previous version")
            return
        for _ in range(3):
            if not link.expect((measurement,), 20):
                sys.exit(f"{path}: version {version} sends no measurements; left unconfirmed, "
                         "the board will restore the previous version")
        link.write(b"MDOTA CONFIRM %d\n" % version)
        answer(b"MDOTA CONFIRMED", 10)
        print(f"{path}: version {version} confirmed")


def main(args: list[str]) -> None:
    confirm = "--no-confirm" not in args
    args = [a for a in args if a != "--no-confirm"]
    if len(args) != 2:
        sys.exit(__doc__)
    target, package = args
    product, version, header, image = load(package)
    if product in SERIAL_PRODUCTS:
        if target == "auto":
            target = find_port(product, SERIAL_PRODUCTS[product][0])
        push_serial(target, product, version, header, image, confirm)
    elif product == "m5core2-accel" and confirm:
        push(find_device() if target == "auto" else target, version, header, image)
    else:
        sys.exit(f"unsupported: {product}" if confirm else "--no-confirm applies to serial devices only")


if __name__ == "__main__":
    main(sys.argv[1:])
