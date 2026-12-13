#!/bin/sh
# usage (on QNX, in this directory, after building):  sudo on -p 40 sh run.sh <path to meddesk-load>
# Server at priority 10, load at 20, client at 30. This script has to outrank the load.
LOAD=$1
[ -x "$LOAD" ] || { echo "usage: sudo on -p 40 sh run.sh <path to meddesk-load>"; exit 2; }
[ -x ./codelab_server ] && [ -x ./codelab_client ] || { echo "build codelab_server and codelab_client first"; exit 2; }
for path in msg socket; do
    on -p 10 ./codelab_server </dev/null &
    sleep 1
    on -p 30 ./codelab_client $path 2 8 &
    sleep 1
    on -p 20 "$LOAD" --seconds 15 </dev/null &
    sleep 18
    slay -f codelab_server >/dev/null 2>&1
    sleep 1
done
rm -f /tmp/codelab.sock
