#ifndef MEDDESK_RECORD_H
#define MEDDESK_RECORD_H

/*
 * Recording file format (docs/decisions/0002-recording-format.md). Portable C.
 *   file  := "MDR1" record*
 *   record:= u16 type, u16 length, payload[length], u32 crc32(type, length, payload)
 * All integers little-endian (both supported targets are little-endian).
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "meddesk/measurement.h"

#define MD_REC_MAGIC "MDR1"
#define MD_REC_MEASUREMENT 1u
#define MD_REC_DEVICE 2u
#define MD_REC_CLOCK 3u
#define MD_REC_MAX_PAYLOAD 64u

typedef struct md_rec_measurement {
    uint64_t timestamp_ns;
    uint32_t device_id;
    uint32_t signal;
    double value;
    uint32_t quality;
    uint32_t reserved;
} md_rec_measurement_t;

typedef struct md_rec_device {
    uint32_t device_id;
    uint32_t simulated;
    char name[16];
} md_rec_device_t;

/* Relates the monotonic timestamps of measurements to wall-clock time, as the gateway knew it. */
typedef struct md_rec_clock {
    uint64_t monotonic_ns;
    uint64_t unix_ns;
} md_rec_clock_t;

static inline uint32_t md_crc32(uint32_t crc, const void *data, size_t n)
{
    const unsigned char *p = (const unsigned char *)data;
    crc = ~crc;
    while (n--) {
        crc ^= *p++;
        for (int i = 0; i < 8; i++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

/* Encodes one record into out (at least MD_REC_MAX_PAYLOAD + 8 bytes). Returns its size. */
static inline size_t md_rec_encode(unsigned char *out, uint16_t type, const void *payload, uint16_t len)
{
    memcpy(out, &type, 2);
    memcpy(out + 2, &len, 2);
    memcpy(out + 4, payload, len);
    uint32_t crc = md_crc32(0, out, 4u + len);
    memcpy(out + 4 + len, &crc, 4);
    return 8u + len;
}

/* Reads one record. Returns 1 on success, 0 at a clean end of file, -1 on a damaged or torn record. */
static inline int md_rec_read(FILE *f, uint16_t *type, unsigned char *payload, uint16_t *len)
{
    unsigned char head[4];
    size_t got = fread(head, 1, 4, f);
    if (got == 0) return 0;
    if (got != 4) return -1;
    memcpy(type, head, 2);
    memcpy(len, head + 2, 2);
    if (*len > MD_REC_MAX_PAYLOAD) return -1;
    if (fread(payload, 1, *len, f) != *len) return -1;
    uint32_t crc;
    if (fread(&crc, 1, 4, f) != 4) return -1;
    return crc == md_crc32(md_crc32(0, head, 4), payload, *len) ? 1 : -1;
}

#endif /* MEDDESK_RECORD_H */
