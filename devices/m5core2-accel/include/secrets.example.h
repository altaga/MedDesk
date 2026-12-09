// Copy to secrets.h (ignored by git) and fill in. The Core2 only joins 2.4 GHz networks.
#pragma once
// Known networks, any number. The Core2 joins the strongest one in range and moves to another if it is lost.
#define WIFI_NETWORKS   {     {"home-network", "its-password"},     {"phone-hotspot", "its-password"},   }
#define MQTT_HOST ""      // the Raspberry Pi: "qnxpi.local" or its IP address
#define MQTT_PORT 1883
#define MQTT_PASSWORD ""  // same line as data/secrets/accel.mqtt on the Pi
