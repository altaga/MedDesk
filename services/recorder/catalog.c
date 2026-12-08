#include "catalog.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* Skips one or more digits, or returns NULL. */
static const char *digits(const char *p)
{
    if (!isdigit((unsigned char)*p)) return NULL;
    while (isdigit((unsigned char)*p)) p++;
    return p;
}

int catalog_parse(const char *file, md_recording_t *out)
{
    if (strncmp(file, "md-", 3)) return -1;
    const char *p = digits(file + 3);
    if (!p || *p != '-' || !(p = digits(p + 1))) return -1;
    if (*p == '-' && !(p = digits(p + 1))) return -1;
    if (strcmp(p, ".mdr") || p - file >= MD_RECORDING_ID) return -1;
    memset(out, 0, sizeof *out);
    memcpy(out->id, file, (size_t)(p - file));
    out->started_s = strtoull(file + 3, NULL, 10);
    return 0;
}

int catalog_find(const catalog_t *c, const char *id)
{
    for (unsigned i = 0; i < c->n; i++)
        if (!strcmp(c->item[i].id, id)) return (int)i;
    return -1;
}

void catalog_remove(catalog_t *c, int index)
{
    if (index < 0 || (unsigned)index >= c->n) return;
    memmove(&c->item[index], &c->item[index + 1], (c->n - (unsigned)index - 1) * sizeof c->item[0]);
    c->n--;
    c->version++;
}

void catalog_put(catalog_t *c, const md_recording_t *r)
{
    int old = catalog_find(c, r->id);
    if (old >= 0) {
        c->item[old] = *r;
        c->version++;
        return;
    }
    unsigned at = c->n;
    while (at && c->item[at - 1].started_s > r->started_s) at--;
    if (c->n == CATALOG_MAX) {
        if (at == 0) return;            /* older than everything kept */
        catalog_remove(c, 0);
        at--;
    }
    memmove(&c->item[at + 1], &c->item[at], (c->n - at) * sizeof c->item[0]);
    c->item[at] = *r;
    c->n++;
    c->version++;
}

void catalog_scan(catalog_t *c, const char *dir)
{
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        md_recording_t r;
        char path[512];
        struct stat st;
        if (catalog_parse(e->d_name, &r) != 0) continue;
        if (snprintf(path, sizeof path, "%s/%s", dir, e->d_name) >= (int)sizeof path) continue;
        if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        r.bytes = (uint64_t)st.st_size;
        if ((uint64_t)st.st_mtime > r.started_s) r.seconds = (uint32_t)((uint64_t)st.st_mtime - r.started_s);
        catalog_put(c, &r);
    }
    closedir(d);
}

void catalog_list(const catalog_t *c, md_recordings_reply_t *out)
{
    memset(out, 0, sizeof *out);
    out->version = c->version;
    out->total = c->n;
    for (unsigned i = c->n; i && out->n < MD_RECORDINGS; i--) out->item[out->n++] = c->item[i - 1];
}
