#ifndef MEDDESK_MQTT_H
#define MEDDESK_MQTT_H

/*
 * The part of MQTT 3.1.1 an adapter needs to receive from one instrument: CONNECT with user and
 * password, PUBLISH at QoS 0, PINGREQ and DISCONNECT. It is not a broker: nothing can subscribe.
 */

#include <stddef.h>
#include <stdint.h>

#define MD_MQTT_MAX 256             /* largest packet accepted, header included */

typedef enum md_mqtt_kind {
    MD_MQTT_NEED_MORE,
    MD_MQTT_CONNECT,
    MD_MQTT_PUBLISH,
    MD_MQTT_PING,
    MD_MQTT_BYE,
    MD_MQTT_BAD                     /* malformed or unsupported: close the connection */
} md_mqtt_kind_t;

/* Pointers refer into the parsed buffer and are not null terminated. */
typedef struct md_mqtt_packet {
    size_t size;                    /* bytes consumed */
    const uint8_t *user, *password, *topic, *payload;
    size_t user_len, password_len, topic_len, payload_len;
} md_mqtt_packet_t;

md_mqtt_kind_t md_mqtt_parse(const uint8_t *buf, size_t len, md_mqtt_packet_t *p);

/* Compares a received field with the expected text in time that does not depend on where they differ. */
int md_mqtt_equals(const uint8_t *got, size_t got_len, const char *expected);

#endif /* MEDDESK_MQTT_H */
