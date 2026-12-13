# WebRTC data channels on QNX

A feasibility port of [libdatachannel](https://github.com/paullouisageneau/libdatachannel) v0.24.8 to
QNX 8.0 on aarch64. The web view uses it ([`../cloud/rtcpeer.cpp`](../cloud/rtcpeer.cpp)); `build.sh` builds
that program too.

## Build and test

```sh
bash scripts/webrtc/build.sh /path/to/work      # clones the pinned sources, patches, builds
scp /path/to/work/out/rtctest <target>:/tmp/ && ssh <target> /tmp/rtctest loop
```

`rtctest answer <offer file> <answer file> <seconds>` answers an offer made by a browser and echoes what
arrives, with the two session descriptions copied by hand.

## What had to change for QNX

| Problem | Fix |
| --- | --- |
| libjuice did not know QNX and drew ICE credentials from `rand()` | `qnx-libjuice-random.patch`: OpenSSL's generator, abort if it fails |
| usrsctp declared `sockaddr_conn` without the BSD length byte (bind failed with `EAFNOSUPPORT`) | `qnx-usrsctp-sockaddr.patch` and `-DHAVE_SCONN_LEN` |
| `CMSG_ALIGN` is only declared for the QNX kernel | defined on the command line |

Media tracks and the library's WebSocket support are compiled out. TLS is the OpenSSL 3 that QNX ships.

## Measured on a Raspberry Pi 5

- Two peers in one process: channel open after 88 ms; 1000 messages of 10 kB out and back in 1.4 s.
- A Chromium browser on the same LAN: channel open after 80 ms; 200 of 200 echoes of 1.3 kB; round trip
  3 ms median, 5.7 ms at the 95th percentile; direct UDP.

Not tested: a browser outside the LAN (needs a STUN server, and behind some NATs a TURN relay), long runs,
several viewers at once.
