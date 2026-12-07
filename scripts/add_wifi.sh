#!/bin/sh
# Adds a Wi-Fi network (for example a phone hotspot) to the QNX target, keeping the ones it has.
# The new network is preferred whenever it is in range. Takes effect at the next reboot.
#
# usage (on the target): sudo sh scripts/add_wifi.sh
CONF=/boot/wpa_supplicant.conf
[ -w "$CONF" ] || { echo "run as root: $CONF is not writable"; exit 1; }

printf 'Network name: '
read -r ssid
printf 'Password: '
stty -echo
read -r psk
stty echo
echo

case "$ssid$psk" in
    *\"*|*\*) echo "double quotes and backslashes are not supported; nothing changed"; exit 1 ;;
esac
[ -n "$ssid" ] && [ ${#psk} -ge 8 ] && [ ${#psk} -le 63 ] ||
    { echo "need a name and a password of 8 to 63 characters; nothing changed"; exit 1; }

cp "$CONF" "$CONF.bak" || exit 1
printf '\nnetwork={\n    ssid="%s"\n    key_mgmt=WPA-PSK\n    ieee80211w=1\n    psk="%s"\n    priority=10\n}\n' \
    "$ssid" "$psk" >> "$CONF" || exit 1
echo "added; previous file saved as $CONF.bak. Reboot to join: sudo shutdown"
