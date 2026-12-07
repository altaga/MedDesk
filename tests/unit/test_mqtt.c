/* Packet parser of the MQTT endpoint. Portable: runs on any host. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "meddesk/mqtt.h"

int main(void)
{
    md_mqtt_packet_t p;
    const uint8_t connect[] = { 0x10, 22, 0, 4, 'M', 'Q', 'T', 'T', 4, 0xC2, 0, 15,
                                0, 1, 'c', 0, 3, 'a', 'b', 'c', 0, 2, 'p', 'w' };
    assert(md_mqtt_parse(connect, sizeof connect, &p) == MD_MQTT_CONNECT);
    assert(p.size == sizeof connect);
    assert(md_mqtt_equals(p.user, p.user_len, "abc"));
    assert(md_mqtt_equals(p.password, p.password_len, "pw"));
    assert(!md_mqtt_equals(p.password, p.password_len, "p"));
    assert(!md_mqtt_equals(p.password, p.password_len, "pwx"));
    assert(!md_mqtt_equals(p.password, p.password_len, ""));
    for (size_t n = 0; n < sizeof connect; n++)
        assert(md_mqtt_parse(connect, n, &p) == MD_MQTT_NEED_MORE);

    uint8_t anonymous[sizeof connect];
    memcpy(anonymous, connect, sizeof connect);
    anonymous[9] = 0x02;                                    /* no user, no password */
    assert(md_mqtt_parse(anonymous, sizeof anonymous, &p) == MD_MQTT_BAD);

    const uint8_t publish[] = { 0x30, 5, 0, 1, 't', 'h', 'i' };
    assert(md_mqtt_parse(publish, sizeof publish, &p) == MD_MQTT_PUBLISH);
    assert(p.topic_len == 1 && p.payload_len == 2 && p.payload[0] == 'h');

    const uint8_t lying[] = { 0x30, 3, 0, 200, 't' };       /* topic longer than the packet */
    assert(md_mqtt_parse(lying, sizeof lying, &p) == MD_MQTT_BAD);
    const uint8_t huge[] = { 0x30, 0xFF, 0x7F };
    assert(md_mqtt_parse(huge, sizeof huge, &p) == MD_MQTT_BAD);
    const uint8_t qos1[] = { 0x32, 5, 0, 1, 't', 0, 1 };
    assert(md_mqtt_parse(qos1, sizeof qos1, &p) == MD_MQTT_BAD);
    const uint8_t ping[] = { 0xC0, 0 };
    assert(md_mqtt_parse(ping, sizeof ping, &p) == MD_MQTT_PING);

    puts("mqtt: ok");
    return 0;
}
