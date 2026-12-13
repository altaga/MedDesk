#!/bin/sh
# On the gateway: (re)start the bridge to the web page, or stop it. Run from the MedDesk directory.
#   sh cloud/start.sh https://<project>.vercel.app
#   sh cloud/start.sh stop
set -u
# pidin as root: without it, another user's process shows only as "python3".
for pid in $(sudo pidin ar | awk '$2 ~ /python3$/ && $3 == "cloud/bridge.py" { print $1 }'); do
    sudo kill "$pid"            # its rtcpeer processes end when their pipes close
done
[ "${1:-stop}" = stop ] && exit 0
# The bridge drops to the MedDesk user, which cannot enter home directories: install the program where the
# services are, root-owned. Its name does not start with meddesk-, so restarting the services ignores it.
PEER=/usr/local/meddesk/bin/rtcpeer
if [ -f build/rtcpeer ]; then
    sudo sh -c "rm -f $PEER && cp build/rtcpeer $PEER && chown root:root $PEER && chmod 755 $PEER" || exit 1
fi
sudo sh -c "nohup python3 cloud/bridge.py --url '$1' --secret-file cloud/ingest.secret \
    --key-file data/secrets/viewer.key --operator-key-file data/secrets/operator.key \
    --peer $PEER </dev/null >cloud/bridge.log 2>&1 &"
sleep 5
cat cloud/bridge.log
