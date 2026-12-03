#ifndef MEDDESK_HUB_H
#define MEDDESK_HUB_H

/* Latest state of every stream, kept in memory for readers. Used by one thread only. */

#include <stdint.h>
#include "meddesk/bus.h"

void hub_init(uint64_t instance);
void hub_hello(const md_hello_t *h);
void hub_measurement(const md_measurement_t *m);
/* Fills everything except the recording counters. */
void hub_snapshot(const md_live_query_t *q, uint64_t now_ns, md_live_reply_t *r);

#endif /* MEDDESK_HUB_H */
