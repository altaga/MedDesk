#ifndef MEDDESK_CATALOG_H
#define MEDDESK_CATALOG_H

/*
 * The recordings that exist in the recording directory, kept in memory so that listing them never touches
 * the disk. Built from file names and sizes only. Portable C; the caller serialises access.
 */

#include <stdint.h>
#include "meddesk/live.h"

#define CATALOG_MAX 1024        /* older recordings stay on disk but are not listed */

typedef struct catalog {
    md_recording_t item[CATALOG_MAX];   /* oldest first */
    unsigned n;
    uint64_t version;
} catalog_t;

/* Fills id and started_s from "md-<unix seconds>-<number>[-<number>].mdr". Returns -1 for any other name. */
int catalog_parse(const char *file, md_recording_t *out);
/* Adds or replaces an entry. */
void catalog_put(catalog_t *c, const md_recording_t *r);
/* Returns the index of an id, or -1. */
int catalog_find(const catalog_t *c, const char *id);
void catalog_remove(catalog_t *c, int index);
/* Reads the directory: size from the file, length from its last change. */
void catalog_scan(catalog_t *c, const char *dir);
void catalog_list(const catalog_t *c, md_recordings_reply_t *out);

#endif /* MEDDESK_CATALOG_H */
