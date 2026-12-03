/* md_dump: verifies and summarizes recording files. Portable C, runs on any host. */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "meddesk/record.h"

#define MAX_KEYS 64

typedef struct stat_row {
    uint32_t device, signal;
    unsigned long long samples, unavailable;
    uint64_t last_ts;
    double max_gap_ms, min, max;
} stat_row_t;

static stat_row_t rows[MAX_KEYS];
static int nrows;

static stat_row_t *row(uint32_t dev, uint32_t sig)
{
    for (int i = 0; i < nrows; i++)
        if (rows[i].device == dev && rows[i].signal == sig) return &rows[i];
    if (nrows == MAX_KEYS) return NULL;
    stat_row_t *r = &rows[nrows++];
    memset(r, 0, sizeof *r);
    r->device = dev;
    r->signal = sig;
    return r;
}

int main(int argc, char **argv)
{
    int bad = 0;
    if (argc < 2) {
        fprintf(stderr, "usage: %s file.mdr...\n", argv[0]);
        return 2;
    }
    for (int a = 1; a < argc; a++) {
        FILE *f = fopen(argv[a], "rb");
        char magic[4];
        if (!f) {
            fprintf(stderr, "%s: cannot open: %s\n", argv[a], strerror(errno));
            bad = 1;
            continue;
        }
        if (fread(magic, 1, 4, f) != 4 || memcmp(magic, MD_REC_MAGIC, 4) != 0) {
            fprintf(stderr, "%s: not a MedDesk recording\n", argv[a]);
            fclose(f);
            bad = 1;
            continue;
        }
        unsigned long long records = 0;
        uint16_t type, len;
        unsigned char p[MD_REC_MAX_PAYLOAD];
        int rc;
        nrows = 0;
        while ((rc = md_rec_read(f, &type, p, &len)) == 1) {
            records++;
            if (type == MD_REC_DEVICE && len == sizeof(md_rec_device_t)) {
                md_rec_device_t d;
                memcpy(&d, p, sizeof d);
                printf("  device %u name=%.16s simulated=%u\n", d.device_id, d.name, d.simulated);
            } else if (type == MD_REC_MEASUREMENT && len == sizeof(md_rec_measurement_t)) {
                md_rec_measurement_t m;
                memcpy(&m, p, sizeof m);
                stat_row_t *r = row(m.device_id, m.signal);
                if (!r) continue;
                if (m.quality == MD_QUALITY_UNAVAILABLE) {
                    r->unavailable++;
                    continue;
                }
                if (r->samples) {
                    double gap = (double)(m.timestamp_ns - r->last_ts) / 1e6;
                    if (gap > r->max_gap_ms) r->max_gap_ms = gap;
                    if (m.value < r->min) r->min = m.value;
                    if (m.value > r->max) r->max = m.value;
                } else {
                    r->min = r->max = m.value;
                }
                r->last_ts = m.timestamp_ns;
                r->samples++;
            }
        }
        fclose(f);
        printf("%s: records=%llu %s\n", argv[a], records,
               rc == 0 ? "all checksums ok" : "STOPPED AT A DAMAGED OR TORN RECORD");
        for (int i = 0; i < nrows; i++)
            printf("  device %u signal %u: samples=%llu unavailable_marks=%llu max_gap=%.1f ms range=[%.3f, %.3f]\n",
                   rows[i].device, rows[i].signal, rows[i].samples, rows[i].unavailable,
                   rows[i].max_gap_ms, rows[i].min, rows[i].max);
        if (rc != 0) bad = 1;
    }
    return bad;
}
