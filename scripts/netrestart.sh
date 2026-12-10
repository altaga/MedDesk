#!/bin/sh
# Fault injection from the dashboard: kill the network stack (io-sock, the Wi-Fi driver and the network
# daemons) and start it again, without rebooting. The supervisor runs it as root when an operator asks for
# it, and only when it was started with --fault-injection. Installed as "netrestart", not "meddesk-...":
# restart.sh waits for every meddesk- process to end, and the reboot timers below sleep for minutes.
#
# Rule: a reboot is armed BEFORE anything is touched. Only this script cancels it, once the board has an
# address again, answers ping from its router and runs its SSH server. If the network does not come back,
# the board reboots, which restores its normal boot configuration: nothing persistent is changed.
# The manual version, confirmed from another computer, is tests/benchmarks/net_recovery.sh.
export PATH=/proc/boot:/system/bin:/system/sbin:/usr/bin:/usr/sbin:/sbin:/bin
STATE=/data/var/meddesk-net
LOG=$STATE/net.log
IFACE=bcm0
START_NET=/system/bin/start_net.sh
START_SSH=/system/etc/startup/startup_ssh.sh
DOWN_S=5            # how long the stack stays down, so the outage can be seen
DEADLINE_S=120      # reboot this long after arming, unless the network is back
BACKUP_S=60         # a second, independent timer fires this much later

# log: the file and the supervisor, whose lines reach the dashboard and the web view. note: the file only,
# for what must not leave the board (addresses, command lines).
log() { echo "$(date +%T) $*" >>"$LOG"; echo "network: $*"; sync; }
note() { echo "$(date +%T) $*" >>"$LOG"; sync; }
address() { ifconfig $IFACE 2>/dev/null | awk '/inet /{print $2; exit}'; }
gateway() { netstat -rn -f inet 2>/dev/null | awk '$1 == "default" {print $2; exit}'; }
waitfor() { i=0; while [ ! -e "$1" ] && [ $i -lt "$2" ]; do sleep 1; i=$((i + 1)); done; [ -e "$1" ]; }

# Process ids whose command line starts with the given program. Some daemons rewrite theirs as "name: ...".
pids_of() {
    for p in /proc/[0-9]*; do
        c=$(cat "$p/cmdline" 2>/dev/null | tr '\0' ' ')
        c=${c%% *}
        case "${c%:}" in "$1" | */"$1") echo "${p#/proc/}" ;; esac
    done
}

# The timer depends on nothing but this shell, sleep, the file system and shutdown.
timer() {   # <id> <seconds>
    sleep "$2"
    [ -f "$STATE/done.$1" ] && exit 0
    log "timer $1 ($2 s): network not back, rebooting"
    shutdown
    sleep 45
    shutdown -f
}

take_down() {
    for name in wpa_supplicant-2.11 dhcpcd sshd mdnsd io-sock; do
        for p in $(pids_of $name); do kill -9 "$p" 2>/dev/null; done
    done
}

bring_up() {    # <io-sock command line> <router>
    log "starting io-sock again, then Wi-Fi, DHCP and SSH (no reboot)"
    $1 >>"$LOG" 2>&1
    waitfor /dev/socket 15 || { log "no /dev/socket"; return 1; }
    sh "$START_NET" </dev/null >>"$LOG" 2>&1
    nohup sh "$START_SSH" </dev/null >/dev/null 2>&1 &
    i=0
    while [ $i -lt 45 ]; do
        [ -n "$(address)" ] && ping -c1 "$2" >/dev/null 2>&1 && [ -n "$(pids_of sshd)" ] && return 0
        sleep 1
        i=$((i + 1))
    done
    return 1
}

run() {
    [ "$(id -u)" = 0 ] || { echo "network: must run as root"; exit 1; }
    mkdir -p "$STATE" || exit 1
    for p in $(pids_of io-sock); do stack=$(cat "/proc/$p/cmdline" | tr '\0' ' '); break; done
    router=$(gateway)
    for f in /proc/boot/shutdown "$START_NET" "$START_SSH"; do
        [ -e "$f" ] || { log "missing $f; nothing was touched"; exit 1; }
    done
    [ -n "$stack" ] && [ -n "$router" ] && [ -n "$(address)" ] ||
        { log "cannot read the current network setup; nothing was touched"; exit 1; }
    id=$(od -An -N4 -tx1 /dev/urandom | tr -d ' \n')
    for after in $DEADLINE_S $((DEADLINE_S + BACKUP_S)); do
        nohup sh "$0" _timer "$id" "$after" </dev/null >/dev/null 2>&1 &
    done
    sleep 1
    n=0
    for p in /proc/[0-9]*; do
        case "$(cat "$p/cmdline" 2>/dev/null | tr '\0' ' ')" in "sh $0 _timer $id "*) n=$((n + 1)) ;; esac
    done
    [ "$n" -ge 2 ] || { log "the reboot timers are not both running; network not touched"; exit 1; }
    log "safety: reboot armed, fires in $DEADLINE_S s unless the network comes back"

    note "kill the network stack ($id): $stack"
    log "kill -9 io-sock (TCP/IP stack and Wi-Fi driver), wpa_supplicant, dhcpcd, sshd, mdnsd"
    t0=$(date +%s)
    take_down
    log "network stack is down (the USB instruments do not go through it). Waiting $DOWN_S s"
    sleep $DOWN_S
    for attempt in 1 2; do
        if [ $attempt = 2 ]; then
            take_down
            sleep 3
        fi
        if bring_up "$stack" "$router"; then
            : >"$STATE/done.$id"
            sync
            note "address $(address)"
            log "network back after $(($(date +%s) - t0)) s (attempt $attempt): address, router and SSH answer. Reboot cancelled"
            exit 0
        fi
        note "attempt $attempt failed: address=$(address) sshd=$(pids_of sshd) dhcpcd=$(pids_of dhcpcd)"
        log "attempt $attempt failed"
    done
    log "network not restored; the board reboots within $DEADLINE_S s of the start"
    exit 1
}

case "$1" in
    _timer) timer "$2" "$3" ;;
    *) run ;;
esac
