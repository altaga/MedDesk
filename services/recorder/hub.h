#ifndef MEDDESK_HUB_H
#define MEDDESK_HUB_H

/* Latest state of every stream, kept in memory for readers. Used by one thread only. */

#include <stdint.h>
#include "meddesk/bus.h"

void hub_init(uint64_t instance);
void hub_hello(const md_hello_t *h);
void hub_measurement(const md_measurement_t *m);
/* Latest condition an adapter reported, with the time it arrived. */
void hub_state(const md_live_state_t *s, uint64_t now_ns);
/*
 * Finds the streams that have been silent for longer than their instrument's limit plus grace_ns and
 * are not marked unavailable yet: their adapter died or hung and cannot say so itself. Marks them,
 * writes one measurement per mark to out for the caller to record, and returns how many.
 */
unsigned hub_expire(uint64_t now_ns, uint64_t grace_ns, md_measurement_t *out, unsigned max);
/* Fills everything except the recording counters. */
void hub_snapshot(const md_live_query_t *q, uint64_t now_ns, md_live_reply_t *r);

#endif /* MEDDESK_HUB_H */
