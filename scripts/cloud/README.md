# Web view

Design and limits: [decision 0007](../../docs/decisions/0007-cloud-view.md). The page and its API are in
[`dashboard/`](../../dashboard/) (`api/`, `vercel.json`).

## Once

1. In `dashboard/`: `vercel link`, then add a Redis store (`vercel integration add upstash/upstash-kv`).
2. Set three random secrets of at least 32 characters as production environment variables:
   `ACCESS_KEY` (what viewers type), `SESSION_SECRET` and `INGEST_SECRET` (what the gateway signs with).
3. `vercel deploy --prod`.
4. Build `rtcpeer` with [`../webrtc/build.sh`](../webrtc/).
5. On the gateway, in the MedDesk directory: copy `bridge.py` and `start.sh` to `cloud/`, `rtcpeer` to
   `build/`, and put `INGEST_SECRET` in `cloud/ingest.secret` (mode 600).

## Each time the gateway boots

```sh
sh cloud/start.sh https://<project>.vercel.app    # sh cloud/start.sh stop to stop
```

Its log is `cloud/bridge.log`. `start.sh` passes the operator key, so web viewers get the fault buttons while
the supervisor runs with `--fault-injection` (see [decision 0007](../../docs/decisions/0007-cloud-view.md)). To
make the web view watch-only, remove `--operator-key-file` from `start.sh`.
