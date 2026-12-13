# 0008: The gateway records only when the operator asks

## Status

Implemented.

## Context

The recorder wrote everything from the moment it started: about 26 MB an hour, one file per start of the
process, with no list and no way to remove any of it except by hand on the target. Most of that data was
nobody's intention to keep.

## Decision

- The recorder starts **not recording**. The operator starts and stops each recording on the gateway's own
  page. Each start makes one file.
- The page lists the recordings (start, length, size). The operator can delete one, after confirming. The
  recording being written cannot be deleted.
- Viewers, including the web view (decision 0007), see the list and whether a recording is running. They
  cannot start, stop or delete: the web service has no way to send orders to the gateway.
- Recording is a state that survives a crash of the recorder, not a reboot: a marker in `/dev/shmem` makes a
  restarted recorder carry on in a new file.
- Live view, staleness marks and the supervision of processes work the same whether or not it is recording.
- All work on the recording file system, including deletion, stays in the recorder's writer thread
  (decision 0004). The list is kept in memory.

## Consequences

- Data that arrives while not recording is not kept anywhere.
- After a power cut or reboot the gateway comes back not recording.
- Between a crash of the recorder and its restart, up to about 1 s of data not yet flushed is lost, and the
  recording continues as a second entry in the list.
- There is no automatic rotation or size limit: files stay until the operator deletes them. A failed write
  ends the recording rather than pretending to continue.
- Deleting is permanent. The gateway keeps an audit line for each order in its log.
- The list shows at most the 64 newest recordings. For files made before this change, the length shown is
  estimated from the time of the last write.
