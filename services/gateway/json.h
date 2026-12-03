#ifndef MEDDESK_GATEWAY_JSON_H
#define MEDDESK_GATEWAY_JSON_H

/*
 * Strict reader for the small flat objects the API accepts: {"name":"text","other":12}.
 * Anything else is rejected: unknown or repeated names, nesting, escapes, trailing bytes.
 * Portable C so it can be tested on any host.
 */

#include <stddef.h>

typedef struct json_field {
    const char *name;
    int is_number;
    char *text;             /* destination for strings */
    size_t text_size;
    long *number;           /* destination for non-negative integers */
    int seen;
} json_field_t;

/* Returns 0 if body is exactly one object using only the given fields, -1 otherwise. */
int json_read_object(const char *body, size_t len, json_field_t *fields, int nfields);

#endif /* MEDDESK_GATEWAY_JSON_H */
