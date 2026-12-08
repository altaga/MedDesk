# recorder

Stores measurements locally in the format of [decision 0002](../../docs/decisions/0002-recording-format.md),
only while the operator has asked for it ([decision 0008](../../docs/decisions/0008-recording-on-request.md)),
and keeps the latest state of every stream in memory for the gateway (`hub.c`); a value older than its
instrument's limit is reported unavailable even if the adapter died without saying so. If no adapter says
so within 0.5 s after that limit, the recorder also writes the "unavailable" mark to the file, so a
recording never shows such an interruption only as missing time. `md_dump` verifies and summarizes
recordings.

Each start makes one file, `md-<unix seconds>-<number>.mdr`. The recorder keeps the list of files in memory
(`catalog.c`) and deletes only files on that list, never the one being written. While recording is on it keeps
a marker, `/dev/shmem/meddesk-recording` (`--state <file>`), so that a restarted recorder carries on in a new
file; the marker does not survive a reboot.

A crash of the recorder loses what was not yet flushed, up to about 1 s in normal operation.
