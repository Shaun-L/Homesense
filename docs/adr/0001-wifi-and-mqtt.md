# 0001: Wi-Fi and MQTT as the radio and protocol

**Status:** Accepted

## Context

The device sits indoors in a home that already has a Wi-Fi router. It sends about 400 bytes once a minute and runs from USB wall power. We considered Wi-Fi, Bluetooth Low Energy and LoRa.

## Decision

Use the ESP32's built-in Wi-Fi and publish over MQTT (PubSubClient) to topics `homesense/<device-id>/{telemetry,event,status,downlink}`.

## Consequences

- No extra hardware or gateway: the home router is enough, and the ESP32 has Wi-Fi built in.
- MQTT gives us a retained last-will message (`offline`) so the server knows when the device drops off, and a retained downlink so the device gets the latest outdoor temperature as soon as it reconnects.
- Wi-Fi uses more power than BLE or LoRa. That is acceptable because the device is wall-powered.
- BLE would need a phone or hub nearby to relay data, and LoRa would need a gateway and is far more range than a home needs.
- The ESP32 only supports 2.4 GHz Wi-Fi, so 5 GHz-only networks (including some phone hotspots) do not work.
