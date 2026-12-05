# HomeSense

A smart home monitor that compares indoor and outdoor temperature and alerts occupants before their home gets uncomfortable. CS244P Internet of Things, Fall 2026, Group 2 (Shaun Lim, Wesley Duong).

An ESP32 reads a BMP280 temperature and pressure sensor, compares the room with a target set on a knob, and shows how comfortable the room is as a face on an OLED screen, with LEDs and a buzzer for alerts. Once a minute it sends a signed reading over Wi-Fi and MQTT to a Node.js server, which stores it in SQLite, adds the outdoor temperature for your location from Open-Meteo, and serves a live dashboard.

```
BMP280 + knob + buttons → ESP32 (face, LEDs, buzzer) ⇄ MQTT broker ⇄ Node.js server (SQLite) → dashboard
                                                                          ↑ Open-Meteo weather
```

## Documentation

| Document | Contents |
|---|---|
| [docs/bom.md](docs/bom.md) | Bill of materials, costs and wiring |
| [docs/adr/](docs/adr/README.md) | Architecture decision records: why it is built this way |
| [docs/test-plan.md](docs/test-plan.md) | How to test each part, plus the 72-hour run |
| [docs/runbook.md](docs/runbook.md) | Fixing problems and routine tasks |

## What you need

- The hardware in [docs/bom.md](docs/bom.md), wired as shown there.
- [PlatformIO](https://platformio.org/) (VS Code extension or `pio` command line) for the firmware.
- [Node.js](https://nodejs.org/) 22.5 or newer for the server (it uses the built-in `node:sqlite`).
- A 2.4 GHz Wi-Fi network that both the board and the server machine join. Campus or public Wi-Fi usually blocks device-to-device traffic, so use a home network or phone hotspot.

## Setup

### 1. Clone and install

```bash
git clone https://github.com/Shaun-L/Homesense.git
cd Homesense/server
npm install
```

### 2. Create the shared signing key

```bash
openssl rand -hex 32
```

The same key goes in both config files below.

### 3. Configure the server

```bash
cp .env.example .env
```

Edit `server/.env`:

- `HOMESENSE_HMAC_KEY`: the key from step 2.
- `LAT`, `LON`: your home's coordinates (right-click the spot in Google Maps to copy them).
- `DASHBOARD_PASS`: leave empty for no login (then the dashboard is only reachable from this computer), or set a password.
- Leave `MQTT_URL=mqtt://localhost:1883` to use the local broker.

### 4. Configure the device

```bash
cd ..
cp include/secrets.example.h include/secrets.h
```

Edit `include/secrets.h`:

- `WIFI_SSID`, `WIFI_PASS`: your 2.4 GHz network.
- `MQTT_HOST`: the server machine's IP address on that network (macOS: `ipconfig getifaddr en0`).
- `MQTT_PORT 1883`, `MQTT_USE_TLS 0`, and empty `MQTT_USER` / `MQTT_PASS` for the local broker.
- `DEVICE_HMAC_KEY`: the key from step 2.

Both files are git-ignored; never commit them.

### 5. Start the broker and server

In two terminals, from `server/`:

```bash
npm run broker
```

```bash
npm start
```

On macOS, keep the computer awake during long runs with `caffeinate -dims`.

### 6. Flash the board

Plug the board in by USB, then from the project folder:

```bash
pio run -t upload
pio device monitor
```

The serial monitor should show `BMP280 ok`, `Wi-Fi up`, `MQTT connected` and `downlink: outdoor ... F` within a few seconds.

### 7. Open the dashboard

http://localhost:8080 shows the current indoor and outdoor temperature, target, pressure, history charts, alerts and device health. It should say Online within a minute.

If something does not work, see [docs/runbook.md](docs/runbook.md).

## Using it

- **Knob:** sets the target temperature (64–82 °F). Comfortable is within 4 °F of the target.
- **Button 1:** silences an alert for 30 minutes.
- **Button 2:** switches between the face and the diagnostics page.
- **LEDs:** green = comfortable, yellow = outside the band, red = alert (10 minutes outside the band) or a rapid temperature or pressure change. Blinking yellow alone means the sensor is not responding.
- **Buzzer:** beeps when an alert starts and every 5 minutes while it lasts (high tone for too hot, low tone for too cold).

Settings such as the comfort band and alert timing are in `include/config.h`.

## Project layout

| Path | Contents |
|---|---|
| `src/main.cpp` | Firmware |
| `include/config.h` | Firmware settings (safe to commit) |
| `include/secrets.example.h` | Template for Wi-Fi, broker and key settings |
| `server/server.js` | MQTT ingest, signature checks, SQLite, weather, dashboard API |
| `server/dashboard.html` | Dashboard page |
| `server/local-broker.js` | Local MQTT broker for testing |
| `server/node-red-functions.js` | Earlier Node-RED version of the signing code, kept for reference |
| `extras/kit_check.cpp` | Original kit check sketch from Lab 1 |
| `docs/` | Handoff documentation |

## Using a hosted broker instead

The firmware supports TLS to a hosted broker such as HiveMQ Cloud. In `include/secrets.h` set `MQTT_HOST` to the broker address, `MQTT_PORT 8883`, `MQTT_USE_TLS 1`, the device's username and password, and paste the broker's root CA certificate into `MQTT_CA_CERT`. In `server/.env` set `MQTT_URL=mqtts://<host>:8883` with the server's own `MQTT_USER` and `MQTT_PASS`. See [ADR 0007](docs/adr/0007-local-broker-for-testing.md).
