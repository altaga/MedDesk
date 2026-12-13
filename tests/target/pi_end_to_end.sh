#!/bin/sh
# Runs on the QNX target, as root, from the repository copy. Starts the real services, injects faults
# while instruments (simulators on another host) are sending, then stops and verifies the recordings.
# usage: pi_end_to_end.sh <build-dir> <seconds>
BIN=$1
SECS=$2
cd "$(dirname "$0")/../.." || exit 1
# Its own recording directory: the test never touches the operator's recordings.
REC=data/test-recordings
CONFIG=data/test-system.conf
mkdir -p $REC
rm -f $REC/*.mdr run.log
sed "s#--dir data/recordings #--dir $REC #" services/system.example.conf >$CONFIG
grep -q -- "--dir $REC " $CONFIG || exit 1
touch /dev/shmem/meddesk-recording     # the recorder starts recording at once, as if the operator had asked
pid_of() { for p in /proc/[0-9]*; do c=$(cat $p/cmdline 2>/dev/null | tr "\0" " "); case "$c" in */"$1"\ *) echo ${p#/proc/}; return;; esac; done; }

on -p 40 "$BIN/meddesk-supervisor" --config $CONFIG --bin "$BIN" </dev/null >/dev/null 2>run.log &
sleep 15
for i in 1 2 3 4 5; do
  p=$(pid_of meddesk-adapter-ecg); echo "FAULT kill ecg adapter pid=$p" >>run.log; [ -n "$p" ] && kill -9 $p
  sleep 3
done
p=$(pid_of meddesk-recorder); echo "FAULT kill recorder pid=$p" >>run.log; [ -n "$p" ] && kill -9 $p
sleep 5
p=$(pid_of meddesk-adapter-spo2); echo "FAULT freeze spo2 adapter pid=$p" >>run.log; [ -n "$p" ] && kill -STOP $p
sleep $((SECS - 35))
p=$(pid_of meddesk-supervisor); [ -n "$p" ] && kill -TERM $p
sleep 4
echo "--- recordings"
rm -f /dev/shmem/meddesk-recording
"$BIN/md_dump" $REC/*.mdr
