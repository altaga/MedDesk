# recorder

Stores measurements locally in the format of [decision 0002](../../docs/decisions/0002-recording-format.md)
and keeps the latest state of every stream in memory for the gateway (`hub.c`); a value older than its
instrument's limit is reported unavailable even if the adapter died without saying so. `md_dump` verifies
and summarizes recordings.

A crash of the recorder loses what was not yet flushed, up to about 1 s in normal operation.
