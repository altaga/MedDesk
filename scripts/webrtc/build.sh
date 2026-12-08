#!/bin/bash
# Cross-compiles libdatachannel (WebRTC data channels only) and the feasibility test for QNX 8.0 aarch64.
#   bash scripts/webrtc/build.sh <work directory outside the repository>
# The pinned sources are cloned into <work>/src if absent. Results: <work>/out/librtc.a and <work>/out/rtctest.
set -eu
[ $# -eq 1 ] || { echo "usage: build.sh <work directory>" >&2; exit 2; }
VERSION=v0.24.8
HERE=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$1"
WORK=$(cd "$1" && pwd)

# On Windows (Git Bash) the compiler needs C:/ style paths.
winpath() { if command -v cygpath >/dev/null; then cygpath -m "$1"; else printf '%s' "$1"; fi; }
HERE=$(winpath "$HERE")
WORK=$(winpath "$WORK")
export QNX_HOST="${QNX_HOST:-$(winpath "$HOME/qnx800/host/win64/x86_64")}"
export QNX_TARGET="${QNX_TARGET:-$(winpath "$HOME/qnx800/target/qnx")}"
BIN=$QNX_HOST/usr/bin

SRC=$WORK/src
OUT=$WORK/out
if [ ! -d "$SRC" ]; then
    git clone --depth 1 --branch $VERSION -c core.autocrlf=false -c advice.detachedHead=false \
        https://github.com/paullouisageneau/libdatachannel.git "$SRC"
    git -C "$SRC" -c core.autocrlf=false submodule update --init --depth 1 deps/plog deps/usrsctp deps/libjuice
fi
for patch in libjuice:qnx-libjuice-random usrsctp:qnx-usrsctp-sockaddr; do
    dir=$SRC/deps/${patch%%:*}
    file=$HERE/${patch#*:}.patch
    git -C "$dir" apply --ignore-whitespace --reverse --check "$file" 2>/dev/null ||
        git -C "$dir" apply --ignore-whitespace "$file"
done

SCTP=$SRC/deps/usrsctp/usrsctplib
JUICE=$SRC/deps/libjuice

compile() {     # <compiler> <object directory> <flags...> -- <sources...>
    local cc=$1 dir=$2; shift 2
    local flags=()
    while [ "$1" != "--" ]; do flags+=("$1"); shift; done
    shift
    rm -rf "$dir"; mkdir -p "$dir"
    local pids=() failed=0 source name
    for source in "$@"; do
        name=$(basename "${source%.*}")
        "$cc" "${flags[@]}" -c "$source" -o "$dir/$name.o" > "$dir/$name.log" 2>&1 &
        pids+=($!)
        if [ ${#pids[@]} -ge 8 ]; then wait "${pids[0]}" || true; pids=("${pids[@]:1}"); fi
    done
    wait || true
    for source in "$@"; do
        name=$(basename "${source%.*}")
        [ -f "$dir/$name.o" ] || { echo "failed: $source" >&2; cat "$dir/$name.log" >&2; failed=1; }
    done
    [ $failed -eq 0 ] || exit 1
    echo "$# files compiled into $(basename "$dir")"
}

# QNX has a BSD socket layer: sockaddr structures start with a length byte.
compile "$BIN/ntoaarch64-gcc" "$OUT/usrsctp" -std=gnu11 -O2 -D_QNX_SOURCE -D_GNU_SOURCE \
    '-DCMSG_ALIGN(n)=__CMSG_ALIGN(n)' -D__Userspace__ -DSCTP_SIMPLE_ALLOCATOR -DSCTP_PROCESS_LEVEL_LOCKS \
    -DHAVE_SYS_QUEUE_H -DHAVE_STDATOMIC_H -DHAVE_SA_LEN -DHAVE_SIN_LEN -DHAVE_SIN6_LEN -DHAVE_SCONN_LEN \
    -I"$SCTP" -- "$SCTP"/*.c "$SCTP"/netinet/*.c "$SCTP"/netinet6/*.c
compile "$BIN/ntoaarch64-gcc" "$OUT/juice" -std=gnu11 -O2 -D_QNX_SOURCE \
    -DJUICE_STATIC -DJUICE_EXPORTS -DUSE_NETTLE=0 -DNO_SERVER \
    -I"$JUICE/include" -I"$JUICE/include/juice" -- "$JUICE"/src/*.c

FLAGS=(-std=gnu++17 -O2 -D_QNX_SOURCE -DRTC_STATIC -DRTC_EXPORTS -DRTC_ENABLE_WEBSOCKET=0
    -DRTC_ENABLE_MEDIA=0 -DRTC_SYSTEM_SRTP=0 -DUSE_GNUTLS=0 -DUSE_NICE=0 -DRTC_SYSTEM_JUICE=0 -DHAVE_SCONN_LEN
    -DJUICE_STATIC -I"$SRC/include" -I"$SRC/include/rtc" -I"$SRC/src" -I"$SRC/deps/plog/include"
    -I"$JUICE/include" -I"$SCTP")
compile "$BIN/ntoaarch64-g++" "$OUT/datachannel" "${FLAGS[@]}" -- "$SRC"/src/*.cpp
compile "$BIN/ntoaarch64-g++" "$OUT/datachannel-impl" "${FLAGS[@]}" -- "$SRC"/src/impl/*.cpp

# "q" appends: two directories hold objects with the same name, which "r" would overwrite.
rm -f "$OUT/librtc.a"
"$BIN/ntoaarch64-ar" qcs "$OUT/librtc.a" \
    "$OUT"/datachannel/*.o "$OUT"/datachannel-impl/*.o "$OUT"/juice/*.o "$OUT"/usrsctp/*.o
for program in "$HERE/rtctest.cpp" "$HERE/../cloud/rtcpeer.cpp"; do
    name=$(basename "${program%.cpp}")
    "$BIN/ntoaarch64-g++" -std=gnu++17 -O2 -Wall -D_QNX_SOURCE -DRTC_STATIC -DRTC_ENABLE_WEBSOCKET=0 \
        -DRTC_ENABLE_MEDIA=0 -I"$SRC/include" "$program" "$OUT/librtc.a" -lssl -lcrypto -lsocket -lm -o "$OUT/$name"
    "$BIN/ntoaarch64-strip" "$OUT/$name"
    echo "built $OUT/$name"
done
