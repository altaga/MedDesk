#!/usr/bin/env python3
"""Drives a running accelerometer adapter over MQTT: what it accepts and what it refuses.

    python3 mqtt_adapter.py <host> <port> <secret file>

The values it publishes are test data: point the recorder at a scratch directory first.
"""
import socket
import struct
import sys
import time


def field(text):
    data = text.encode()
    return struct.pack(">H", len(data)) + data


def packet(kind, body):
    assert len(body) < 128
    return bytes([kind, len(body)]) + body


def login(host, port, user, password):
    link = socket.create_connection((host, port), timeout=3)
    link.sendall(packet(0x10, field("MQTT") + bytes([4, 0xC2, 0, 15]) + field("test") + field(user) + field(password)))
    return link, link.recv(4)


def publish(link, topic, line):
    link.sendall(packet(0x30, field(topic) + line.encode()))


def closed(link):
    try:
        return link.recv(1) == b""
    except ConnectionError:
        return True
    except socket.timeout:
        return False


def main():
    host, port = sys.argv[1], int(sys.argv[2])
    with open(sys.argv[3]) as handle:
        password = handle.readline().strip()

    link, answer = login(host, port, "accel", "wrong-password-000000")
    assert answer == b"\x20\x02\x00\x05" and closed(link), "wrong password must be refused"
    link, answer = login(host, port, "other", password)
    assert answer == b"\x20\x02\x00\x05", "wrong user must be refused"
    link = socket.create_connection((host, port), timeout=3)
    publish(link, "meddesk/accel", "MDDEV1 ACC 1 9 9 9")
    assert closed(link), "publishing without logging in must be refused"

    good, answer = login(host, port, "accel", password)
    assert answer == b"\x20\x02\x00\x00", "right credentials must be accepted"
    intruder, _ = login(host, port, "accel", "wrong-password-000000")
    good.sendall(b"\xc0\x00")
    assert good.recv(2) == b"\xd0\x00", "a refused login must not displace the instrument"

    for seq in range(50):
        publish(good, "meddesk/accel", f"MDDEV1 ACC {seq} 0.25 -0.5 1.0")
        time.sleep(0.04)
    publish(good, "meddesk/accel", "MDDEV1 ACC 50 99 0 0")       # out of range: counted, not stored
    publish(good, "meddesk/accel", "garbage")
    good.sendall(b"\xc0\x00")
    assert good.recv(2) == b"\xd0\x00", "bad lines are rejected without closing the session"
    publish(good, "other/topic", "MDDEV1 ACC 51 0 0 0")
    assert closed(good), "another topic must close the session"
    time.sleep(1.5)                                              # past --stale-ms
    print("mqtt adapter: ok")


if __name__ == "__main__":
    main()
