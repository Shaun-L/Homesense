# HomeSense (IOT_LAB)

ESP32 indoor comfort monitor plus a local MQTT ingest server and dashboard.

## Secrets (do not commit)

Wi-Fi, MQTT, HMAC, and dashboard credentials stay on each machine.

1. Copy `include/secrets.example.h` to `include/secrets.h` and fill in your values.
2. Copy `server/.env.example` to `server/.env` and use the **same** HMAC key as `DEVICE_HMAC_KEY`.

`include/secrets.h`, `server/.env`, `node_modules`, `.pio`, and local databases are git-ignored.

## Firmware

Open this folder in PlatformIO, then build/upload the `esp32dev` environment.

## Server

```bash
cd server
npm install
npm start
```

Optional local broker: `npm run broker` (see `server/local-broker.js`). Dashboard: http://localhost:8080
