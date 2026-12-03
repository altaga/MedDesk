#ifndef MEDDESK_GATEWAY_FEED_H
#define MEDDESK_GATEWAY_FEED_H

/*
 * One thread pulls state from the recorder and the supervisor over the bus. HTTP clients only read
 * what it collected, so slow or numerous clients never add load to the acquisition path.
 */

#include <stddef.h>
#include <stdint.h>
#include "meddesk/live.h"

#define FEED_JSON_MAX (128 * 1024)

int feed_start(void);
/* Blocks until there is something newer than *seen, at most timeout_ms. */
void feed_wait(uint64_t *seen, int timeout_ms);
/* Writes the current state as one JSON object. *cursor is the next waveform sample wanted;
 * pass UINT64_MAX the first time to receive the most recent backlog. Returns the length. */
size_t feed_json(char *out, size_t size, uint64_t *cursor, unsigned backlog);
/* Asks the supervisor to inject a fault. Returns 0 or an errno value. */
int feed_fault(const md_fault_t *fault);

#endif /* MEDDESK_GATEWAY_FEED_H */
