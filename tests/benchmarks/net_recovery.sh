#!/bin/sh
# R2 on the target: kill the network stack (io-sock) and start it again without rebooting, with a reboot
# as the way back if that fails. Run as root through r2_network.py on the computer that must be able to
# reconnect; see that file.
#
# Rule: a reboot is armed BEFORE anything is touched, and only a confirmation that arrives over a new SSH
# connection cancels it. The target saying "the network is back" is not enough.
# Nothing persistent is changed, so a reboot returns the system to its normal boot configuration.
#
#   net_recovery.sh preflight            checks only, changes nothing
#   net_recovery.sh rehearse <id>        arms the reboot and touches nothing else: the target WILL reboot
#   net_recovery.sh run <id>             the real test; needs a confirmed rehearsal
#   net_recovery.sh confirm <id>         cancels the armed reboot (sent from the other computer)
#   net_recovery.sh status               boot id and log
export PATH=/proc/boot:/system/bin:/system/sbin:/usr/bin:/usr/sbin:/sbin:/bin
STATE=/data/var/meddesk-r2
LOG=$STATE/r2.log
SELF=$(cd "$(dirname "$0")" && pwd)/$(basename "$0")
IFACE=bcm0
START_NET=/system/bin/start_net.sh
START_SSH=/system/etc/startup/startup_ssh.sh
REHEARSE_S=90       # reboot this long after arming a rehearsal
DEADLINE_S=180      # reboot this long after arming a real run, unless confirmed
BACKUP_S=60         # a second, independent timer fires this much later

log() { echo "$(date +%T) $*" >>"$LOG"; sync; }
die() { echo "net_recovery: $*" >&2; exit 1; }
# Identifies the current boot without trusting the clock: this board reports a boot time of 1970 until the
# network has set the date, so two boots can look the same. /dev/shmem is memory and empties on reboot.
boot_id() {
    f=/dev/shmem/meddesk-r2-boot
    [ -s $f ] || od -An -N8 -tx1 /dev/urandom | tr -d ' \n' >$f
    cat $f
}
address() { ifconfig $IFACE 2>/dev/null | awk '/inet /{print $2; exit}'; }
gateway() { netstat -rn -f inet 2>/dev/null | awk '$1 == "default" {print $2; exit}'; }

# Process ids whose command line starts with the given program. Some daemons rewrite theirs as "name: ...".
pids_of() {
    for p in /proc/[0-9]*; do
        c=$(cat "$p/cmdline" 2>/dev/null | tr '\0' ' ')
        c=${c%% *}
        case "${c%:}" in "$1" | */"$1") echo "${p#/proc/}" ;; esac
    done
}

preflight() {
    [ "$(id -u)" = 0 ] || die "must run as root"
    for f in /proc/boot/shutdown "$START_NET" "$START_SSH" /system/etc/io-sock.conf \
             /data/var/etc/settings/wpa_supplicant.conf; do
        [ -e "$f" ] || die "missing $f"
    done
    [ -n "$(address)" ] || die "$IFACE has no address"
    [ -n "$(gateway)" ] || die "no default route"
    [ -n "$(pids_of io-sock)" ] || die "io-sock is not running"
    for name in sshd wpa_supplicant-2.11 dhcpcd; do
        # If one of these cannot be found it would not be killed, and would block its own replacement.
        [ -n "$(pids_of $name)" ] || die "$name is not running or cannot be identified"
    done
    echo "address=$(address) gateway=$(gateway) boot=$(boot_id)"
}

# The timer. It depends on nothing but this shell, sleep, the file system and shutdown.
timer() {   # <id> <seconds>
    sleep "$2"
    [ -f "$STATE/confirmed.$1" ] && exit 0
    log "timer $1 ($2 s): not confirmed, rebooting"
    shutdown
    sleep 45
    log "timer $1: still running, forcing the reboot"
    shutdown -f
}

arm() {     # <id> <seconds>
    for after in "$2" $(($2 + BACKUP_S)); do
        on -p 60 nohup sh "$SELF" _timer "$1" "$after" </dev/null >/dev/null 2>&1 &
    done
    sleep 2
    n=0
    for p in /proc/[0-9]*; do
        case "$(cat "$p/cmdline" 2>/dev/null | tr '\0' ' ')" in
            "sh $SELF _timer $1 "*) n=$((n + 1)) ;;
        esac
    done
    [ "$n" -ge 2 ] || die "the reboot timers are not both running; network not touched (a timer that did start still reboots)"
    log "armed $1: reboot in $2 s and again in $(($2 + BACKUP_S)) s unless confirmed"
}

bring_up() {    # <io-sock command line>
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

take_down() {
    for name in wpa_supplicant-2.11 dhcpcd sshd mdnsd io-sock; do
        for p in $(pids_of $name); do kill -9 "$p" 2>/dev/null; done
    done
}

worker() {  # <id>
    for p in $(pids_of io-sock); do stack=$(cat "/proc/$p/cmdline" | tr '\0' ' '); break; done
    gw=$(gateway)
    [ -n "$stack" ] && [ -n "$gw" ] || { log "cannot read the current setup; nothing was touched"; exit 1; }
    sleep 5     # let the SSH command that started us return
    log "kill the network stack: $stack"
    take_down
    sleep 10
    for attempt in 1 2; do
        if [ $attempt = 2 ]; then
            take_down
            sleep 3
        fi
        t0=$(date +%s)
        log "restart attempt $attempt"
        if bring_up "$stack" "$gw"; then
            log "network back after $(($(date +%s) - t0)) s, address $(address); waiting for confirmation of $1"
            exit 0
        fi
        log "attempt $attempt failed: address=$(address) sshd=$(pids_of sshd) dhcpcd=$(pids_of dhcpcd)"
    done
    log "network not restored; leaving it to the reboot timer"
}

case "$1" in
    preflight) preflight ;;
    rehearse)
        [ -n "$2" ] || die "missing id"
        preflight >/dev/null || exit 1
        mkdir -p "$STATE"
        arm "$2" $REHEARSE_S
        echo "armed: rebooting in $REHEARSE_S s" ;;
    run)
        [ -n "$2" ] || die "missing id"
        preflight >/dev/null || exit 1
        [ -f "$STATE/rehearsed" ] || die "no confirmed rehearsal: the reboot path has not been shown to work"
        arm "$2" $DEADLINE_S
        on -p 60 nohup sh "$SELF" _worker "$2" </dev/null >>"$LOG" 2>&1 &
        echo "started: reconnect and confirm within $DEADLINE_S s, or the target reboots" ;;
    confirm)
        [ -n "$2" ] || die "missing id"
        : >"$STATE/confirmed.$2"
        sync
        log "confirmed $2 from the other computer: reboot cancelled" ;;
    rehearsed) : >"$STATE/rehearsed"; sync; log "rehearsal passed" ;;
    status) echo "boot=$(boot_id) address=$(address)"; tail -40 "$LOG" 2>/dev/null ;;
    _timer) timer "$2" "$3" ;;
    _worker) worker "$2" ;;
    *) die "usage: preflight | rehearse <id> | run <id> | confirm <id> | status" ;;
esac
