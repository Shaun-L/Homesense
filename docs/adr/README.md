# Architecture decision records

Each record explains one design choice: the situation, what we decided, and what it costs us.

| # | Decision | Status |
|---|---|---|
| [0001](0001-wifi-and-mqtt.md) | Wi-Fi and MQTT as the radio and protocol | Accepted |
| [0002](0002-outdoor-temperature-from-open-meteo.md) | Outdoor temperature from Open-Meteo instead of an outdoor sensor | Accepted |
| [0003](0003-single-node-server-with-sqlite.md) | One Node.js server with SQLite instead of Node-RED, InfluxDB and Grafana | Accepted |
| [0004](0004-hmac-message-signing.md) | HMAC-SHA256 message signing (ATECC608A later) | Accepted, to be replaced |
| [0005](0005-comfort-logic-on-the-device.md) | Comfort rule and alerts run on the device | Accepted |
| [0006](0006-offline-queue-in-ram.md) | 12-hour offline queue in RAM | Accepted |
| [0007](0007-local-broker-for-testing.md) | Local MQTT broker on the server host | Accepted, to be replaced |
