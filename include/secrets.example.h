// Copy this file to include/secrets.h and fill it in. secrets.h is git-ignored: never commit it.
#pragma once

#define WIFI_SSID "your-wifi-name"
#define WIFI_PASS "your-wifi-password"

// MQTT broker. For a quick local test: MQTT_USE_TLS 0, port 1883, a Mosquitto on your laptop.
// For the real deployment use TLS (port 8883) with a per-device username/password.
#define MQTT_HOST "your-broker.example.com"
#define MQTT_PORT 8883
#define MQTT_USE_TLS 1
#define MQTT_USER "homesense-01"
#define MQTT_PASS "per-device-password"

// Shared key for HMAC-SHA256 message signing (device <-> server). Generate with:
//   openssl rand -hex 32
// Interim until the ATECC608A signing from Lab 6 replaces it.
#define DEVICE_HMAC_KEY "paste-64-hex-chars-here"

// Root CA certificate of your broker (PEM). HiveMQ Cloud and most hosted brokers use
// Let's Encrypt: paste https://letsencrypt.org/certs/isrgrootx1.pem here.
static const char MQTT_CA_CERT[] = R"EOF(
-----BEGIN CERTIFICATE-----
paste the PEM certificate here
-----END CERTIFICATE-----
)EOF";
