#!/bin/sh
# Target side of product_bench.py. Runs as root from the repository copy on QNX.
# usage: target.sh start [starved] | stop | load-delayed <priority> <seconds> | kills <count> <load-priority|0> | sample
#        offline <seconds> | internet | online
cd "$(dirname "$0")/../.." || exit 1
BIN=/usr/local/meddesk/bin
STATE=data/bench
# A real connection to an address on the internet (ping is filtered by many networks).
running() { pidin ar | grep -v grep | grep -q "bin/meddesk-supervisor "; }
internet() { curl -s -m 5 -o /dev/null http://www.google.com/generate_204; }

case "$1" in
start)
    # A supervisor left running would be measured instead of the build being installed.
    if running; then echo "services already running: stop them first"; exit 1; fi
    sh scripts/install.sh "$BIN" >/dev/null || exit 1
    # Its own recording directory: a benchmark never touches the operator's recordings.
    mkdir -p data/test-recordings $STATE
    rm -f data/test-recordings/*.mdr run.log
    CONFIG=$STATE/system.conf
    sed 's#--dir data/recordings #--dir data/test-recordings #' services/system.example.conf >$CONFIG
    grep -q -- '--dir data/test-recordings ' $CONFIG || exit 1
    if [ "$2" = starved ]; then
        # R1 only: put the recorder deliberately below the load, so that serving a publish depends on
        # the priority the adapter passes with its message.
        sed 's/^recorder 25 /recorder 14 /' $STATE/system.conf >$STATE/starved.conf
        CONFIG=$STATE/starved.conf
        grep -q '^recorder 14 ' $CONFIG || exit 1
    fi
    touch /dev/shmem/meddesk-recording     # recording is what is being measured
    on -p 40 "$BIN/meddesk-supervisor" --config $CONFIG --bin "$BIN" </dev/null >/dev/null 2>run.log &
    sleep 3
    running || { echo "the supervisor did not stay up:"; cat run.log; exit 1; }
    ;;
stop)
    slay -f -s TERM meddesk-supervisor >/dev/null 2>&1
    sleep 5
    rm -f /dev/shmem/meddesk-recording
    ;;
load-delayed)
    # Starts after SSH has returned: under this load SSH gets no CPU. The load reports what it consumed.
    mkdir -p $STATE
    rm -f $STATE/load.txt
    on -p 45 sh -c "sleep 3; on -p $2 $BIN/meddesk-load --seconds $3 >$STATE/load.txt" </dev/null >/dev/null 2>&1 &
    ;;
kills)
    # One tool does the whole loop and starts the load itself; it outranks the load. 2.6 s between
    # kills stays under the supervisor's crash-loop limit.
    mkdir -p $STATE
    if [ "$3" -gt 0 ]; then
        "$PWD/build/md_kill_loop" /meddesk-adapter-ecg "$2" 2600 "$BIN/meddesk-load" "$3" $(($2 * 26 / 10 + 10)) >$STATE/load.txt
    else
        "$PWD/build/md_kill_loop" /meddesk-adapter-ecg "$2" 2600 >$STATE/load.txt
    fi
    cat $STATE/load.txt
    ;;
sample)
    pidin times | grep meddesk
    pidin -F "%a %28n %c %d" | grep meddesk
    ;;
offline)
    # Blocks everything that is not on the local network with the packet filter. Removing the default
    # route is not enough: the DHCP client puts it back.
    if ! pfctl -s info 2>/dev/null | grep -q "^Status: Disabled"; then echo "packet filter already in use"; exit 1; fi
    dev=$(route -n get default 2>/dev/null | sed -n 's/^ *interface: //p')
    lan=$(ifconfig "$dev" 2>/dev/null | sed -n 's/.*inet \([0-9]*\.[0-9]*\.[0-9]*\)\.[0-9]* netmask 0xffffff00 .*/\1.0\/24/p')
    [ -n "$dev" ] && [ -n "$lan" ] || { echo "expected a /24 local network behind the default route"; exit 1; }
    internet || { echo "no internet to begin with: the test would prove nothing"; exit 1; }
    # Stateless, so that the SSH session that is already open keeps working.
    cat >$STATE/offline.pf <<RULES
pass out quick on $dev inet from any to { $lan, 255.255.255.255, 224.0.0.0/4 } no state
pass out quick on $dev inet6 from any to { fe80::/10, ff00::/8 } no state
block drop out quick on $dev all
pass in quick on $dev inet from $lan to any no state
pass in quick on $dev inet6 from fe80::/10 to any no state
block drop in quick on $dev all
RULES
    # Lifts itself even if the benchmark is interrupted.
    on -p 45 sh -c "sleep $2; pfctl -d; pfctl -F rules" </dev/null >/dev/null 2>&1 &
    pfctl -f $STATE/offline.pf >/dev/null 2>&1       # exits non-zero for a missing optional file
    pfctl -e >/dev/null 2>&1
    if ! pfctl -s info 2>/dev/null | grep -q "^Status: Enabled" || internet; then
        pfctl -d >/dev/null 2>&1; echo "could not cut off the internet"; exit 1
    fi
    echo "offline: only $lan reachable on $dev"
    ;;
internet)
    if internet; then echo "internet=reachable"; else echo "internet=unreachable"; fi
    ;;
online)
    pfctl -d >/dev/null 2>&1
    pfctl -F rules >/dev/null 2>&1
    if internet; then echo "internet reachable again"; else echo "internet still unreachable"; fi
    ;;
*)
    echo "unknown command" >&2
    exit 2
    ;;
esac
