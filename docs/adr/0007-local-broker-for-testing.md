# 0007: Local MQTT broker on the server host

**Status:** Accepted for this project, to be replaced by a hosted broker with TLS

## Context

The firmware supports TLS to a hosted broker such as HiveMQ Cloud (`MQTT_USE_TLS 1`, port 8883, CA certificate in `secrets.h`). For development we needed something that worked immediately. Homebrew's Mosquitto would not install on our Intel Mac.

## Decision

Run a small broker in Node (aedes, `npm run broker`) on the same machine as the server, on port 1883 without TLS or a password. The device connects to that machine's LAN IP address (`MQTT_HOST`).

## Consequences

- No accounts or certificates to set up; it works on any network where the device can reach the laptop.
- Traffic is not encrypted and the broker has no login, so this is only acceptable on a trusted home network.
- The laptop's IP changes when it changes networks, which means editing `MQTT_HOST` and reflashing. Campus and public Wi-Fi often block device-to-device traffic entirely.
- The broker and server stop when the laptop sleeps. This caused the one outage in our 72-hour test.
- Moving to a hosted broker with TLS and per-device logins fixes all of these and needs only `secrets.h` changes on the device and `MQTT_URL`, `MQTT_USER`, `MQTT_PASS` on the server.
