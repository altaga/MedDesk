#!/bin/sh
# Installs the built services on the QNX target, on a different file system from the recordings.
#
# Why: while the recorder makes data durable, other operations on that file system have to wait, tens
# of milliseconds on a microSD card. Starting a program from it waits too, which slows down restarts.
# Installing also means that the supervisor, which runs as root, only executes root-owned files.
#
# usage (as root, from the repository, with the services stopped): sh scripts/install.sh [destination]
cd "$(dirname "$0")/.." || exit 1
DEST=${1:-/usr/local/meddesk/bin}
[ -x build/meddesk-supervisor ] || { echo "build first: cmake -S services -B build && cmake --build build"; exit 1; }
mkdir -p "$DEST" data/recordings || exit 1
for f in build/meddesk-*; do
    to=$DEST/${f#build/}
    # Replace rather than overwrite: just after a stop the old file can still be busy.
    rm -f "$to" && cp "$f" "$to" && chown root:root "$to" && chmod 755 "$to" || exit 1
done
fs() { df -k "$1" | tail -1 | sed 's/ .*//'; }
if [ "$(fs "$DEST")" = "$(fs data/recordings)" ]; then
    echo "warning: $DEST is on the same file system as data/recordings; restarts will wait for disk writes"
fi
echo "installed in $DEST"
echo "start: $DEST/meddesk-supervisor --config config/system.example.conf --bin $DEST"
