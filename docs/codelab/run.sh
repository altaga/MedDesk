#!/bin/sh
# Runs the experiment twice: once over QNX messages, once over a Unix domain socket.
# usage (on QNX, in this folder, after building):  sudo on -p 40 sh run.sh [fixed]
#   fixed   start the server with a fixed-priority channel (exercise 2)
#
# Priorities: server 10, load 20, client 30. This script runs at 40 so that it can still act while the
# load owns every CPU. Your SSH session runs at 10: it will freeze while each load runs. That is expected.
MODE=$1
for f in codelab_server codelab_client codelab_load; do
    [ -x ./$f ] || { echo "$f not found: build first (step 3)"; exit 2; }
done
for path in msg socket; do
    echo "--- $path${MODE:+ ($MODE channel)}: the load starts in 2 s and runs for 15 s"
    on -p 10 ./codelab_server $MODE </dev/null &
    sleep 1
    on -p 30 ./codelab_client $path 2 8 &          # connect, wait 2 s, then call for 8 s
    sleep 1
    on -p 20 ./codelab_load 15 </dev/null &
    sleep 18
    slay -f codelab_server >/dev/null 2>&1
    sleep 1
done
rm -f /tmp/codelab.sock
