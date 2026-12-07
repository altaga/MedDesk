#include "meddesk/mqtt.h"

#include <string.h>

/* One length-prefixed field. Returns 0 and advances *at, or -1 if it does not fit. */
static int field(const uint8_t *buf, size_t end, size_t *at, const uint8_t **out, size_t *len)
{
    if (end - *at < 2) return -1;
    size_t n = ((size_t)buf[*at] << 8) | buf[*at + 1];
    if (end - *at - 2 < n) return -1;
    *out = buf + *at + 2;
    *len = n;
    *at += 2 + n;
    return 0;
}

static md_mqtt_kind_t connect_packet(const uint8_t *buf, size_t at, size_t end, md_mqtt_packet_t *p)
{
    static const uint8_t magic[] = { 0, 4, 'M', 'Q', 'T', 'T', 4 };     /* protocol level 4 = 3.1.1 */
    const uint8_t *client;
    size_t client_len;
    if (end - at < sizeof magic + 3 || memcmp(buf + at, magic, sizeof magic) != 0) return MD_MQTT_BAD;
    uint8_t flags = buf[at + sizeof magic];
    /* User and password required, no will message, reserved bit clear. */
    if ((flags & 0xC0) != 0xC0 || (flags & 0x3D) != 0) return MD_MQTT_BAD;
    at += sizeof magic + 3;                                             /* flags and keep alive */
    if (field(buf, end, &at, &client, &client_len) != 0) return MD_MQTT_BAD;
    if (field(buf, end, &at, &p->user, &p->user_len) != 0) return MD_MQTT_BAD;
    if (field(buf, end, &at, &p->password, &p->password_len) != 0) return MD_MQTT_BAD;
    return at == end ? MD_MQTT_CONNECT : MD_MQTT_BAD;
}

md_mqtt_kind_t md_mqtt_parse(const uint8_t *buf, size_t len, md_mqtt_packet_t *p)
{
    memset(p, 0, sizeof *p);
    if (len < 2) return MD_MQTT_NEED_MORE;
    size_t body = buf[1] & 0x7F, at = 2;
    if (buf[1] & 0x80) {
        if (len < 3) return MD_MQTT_NEED_MORE;
        if (buf[2] & 0x80) return MD_MQTT_BAD;          /* far beyond MD_MQTT_MAX */
        body += (size_t)buf[2] * 128;
        at = 3;
    }
    size_t end = at + body;
    if (end > MD_MQTT_MAX) return MD_MQTT_BAD;
    if (len < end) return MD_MQTT_NEED_MORE;
    p->size = end;

    switch (buf[0]) {
    case 0x10:
        return connect_packet(buf, at, end, p);
    case 0x30:                                          /* PUBLISH, QoS 0, not retained */
        if (field(buf, end, &at, &p->topic, &p->topic_len) != 0) return MD_MQTT_BAD;
        p->payload = buf + at;
        p->payload_len = end - at;
        return MD_MQTT_PUBLISH;
    case 0xC0:
        return body == 0 ? MD_MQTT_PING : MD_MQTT_BAD;
    case 0xE0:
        return body == 0 ? MD_MQTT_BYE : MD_MQTT_BAD;
    default:
        return MD_MQTT_BAD;
    }
}

int md_mqtt_equals(const uint8_t *got, size_t got_len, const char *expected)
{
    size_t n = strlen(expected);
    unsigned diff = (unsigned)(got_len ^ n);
    for (size_t i = 0; i < got_len; i++) diff |= (unsigned)(got[i] ^ (n ? (uint8_t)expected[i % n] : 0));
    return diff == 0 && n > 0;
}
