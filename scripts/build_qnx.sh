#!/bin/bash
# Cross-compiles the QNX services on the build PC with the QNX SDP, from the same sources and options as
# services/CMakeLists.txt. The compiler on the Raspberry Pi image lacks headers the adapters need
# (sys/dcmd_chr.h), so the services are built here and copied into the target's build/ directory, which
# scripts/install.sh installs from.
#
#   QNX_SDP=<sdp directory> bash scripts/build_qnx.sh [output directory, default build-qnx]
#   scp build-qnx/* <target>:<repository>/build/
set -e
[ -f "${QNX_SDP:-}/qnxsdp-env.sh" ] || { echo "set QNX_SDP to the QNX SDP directory (the one with qnxsdp-env.sh)"; exit 1; }
source "$QNX_SDP/qnxsdp-env.sh" >/dev/null
export QNX_HOST QNX_TARGET
cd "$(dirname "$0")/.."
OUT=${1:-build-qnx}
CC=ntoaarch64-gcc
S=services
mkdir -p "$OUT"
FLAGS="-std=gnu11 -O2 -g -Wall -Wextra -D_QNX_SOURCE -I$S/common/include -I$S/bus/include -I$S/adapters/common/include"
BUS=$S/bus/bus.c
ADAPTER="$S/adapters/common/adapter.c $S/adapters/common/mqtt.c $BUS"
for name in ecg spo2 accel; do
    $CC $FLAGS -o "$OUT/meddesk-adapter-$name" "$S/adapters/$name/$name.c" $ADAPTER -lsocket -lm
done
$CC $FLAGS -o "$OUT/meddesk-recorder" $S/recorder/recorder.c $S/recorder/hub.c $S/recorder/catalog.c $BUS
$CC $FLAGS -o "$OUT/meddesk-gateway" $S/gateway/gateway.c $S/gateway/feed.c $S/gateway/json.c $BUS -lsocket -lm
$CC $FLAGS -o "$OUT/meddesk-load" $S/load/load.c
$CC $FLAGS -o "$OUT/meddesk-supervisor" $S/supervisor/supervisor.c $BUS
$CC $FLAGS -I$S/recorder -o "$OUT/test_hub" tests/unit/test_hub.c $S/recorder/hub.c $BUS
echo "built in $OUT"
