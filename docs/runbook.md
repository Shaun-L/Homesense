# Runbook

What to do when something goes wrong, and how to run routine tasks. Start with the dashboard at http://localhost:8080 (status pill, event log, device health).

## Quick checks

| Where | What it tells you |
|---|---|
| Dashboard status pill | Online or Offline, and time since the last reading |
| Dashboard events | `boot` (with reset reason), `online`/`offline`, `mqtt_connected` (`offline_s`, `queued`, `dropped`), `alert_on`/`alert_off`, `bad_signature`, `weather_error` |
| OLED diagnostics page (press button 2) | Wi-Fi state and signal, IP, MQTT state, boot and sequence number, queue size, dropped readings, uptime, NTP, last reset reason |
| Serial monitor (`pio device monitor`, 115200 baud) | Every step the device takes, with timestamps |

## Problems

### Dashboard says Offline

1. Check the board has power and the OLED is on. If the OLED is blank, unplug and replug it.
2. Press button 2 to see the diagnostics page (the main page's bottom line also shows `W+/-` and `M+/-`).
   - **`WiFi down`:** check the network name and password in `include/secrets.h`, and that the network is 2.4 GHz. On an iPhone hotspot, turn on Maximize Compatibility and keep the hotspot screen open while the board connects.
   - **`WiFi ok` but `MQTT down rc=-2`** (serial: `MQTT connect failed (state -2)`): the device cannot reach the broker. Go to the next step.
3. On the server machine, check the broker and server are running (`npm run broker`, `npm start` in `server/`).
4. Check the server machine's IP still matches `MQTT_HOST`: run `ipconfig getifaddr en0` on macOS. If it changed, update `include/secrets.h` and reflash.
5. Make sure the board and the server machine are on the same network. Campus and public Wi-Fi often block device-to-device traffic; use a home network or hotspot.
6. Once it reconnects, the `mqtt_connected` event shows how long it was offline and how many queued readings it resent.

### `bad_signature` events

The device and server keys differ. Copy `DEVICE_HMAC_KEY` from `include/secrets.h` into `HOMESENSE_HMAC_KEY` in `server/.env`, restart the server, and reflash if you changed the device side. Repeated bad signatures with the right keys mean someone else is publishing to the broker: turn on broker authentication.

### Outdoor temperature missing or stale

Look for `weather_error` events. The server needs internet access to reach Open-Meteo; it retries every 60 s. Check `LAT` and `LON` in `server/.env`. The device hides the outdoor value after 1 hour without an update.

### Indoor reading shows ERR, or serial says `BMP280 not found`

Check the BMP280 wiring: SDA to GPIO 21, SCL to GPIO 22, 3.3 V and GND. Reseat the jumpers and reset the board.

### Readings look too warm

The ESP32 heats the sensor. Move the BMP280 away from the board, compare with a reference thermometer, and set `TEMP_OFFSET_F` in `include/config.h`.

### Unexpected reboots

The `boot` event's reason says why: `poweron` (power was lost), `task_wdt` (the firmware hung for 60 s and the watchdog restarted it), `brownout` (power supply too weak; try another cable or adapter), `panic` (crash; check serial output).

### Gaps in the data

The health panel lists gaps over 2.5 minutes. The device queues up to 12 hours of readings, so a gap that stays missing means the device lost power or rebooted during an outage (the queue is in RAM), or it was offline for more than 12 hours (`dropped` goes up).

## Routine tasks

| Task | How |
|---|---|
| Start everything | `cd server && npm run broker` in one terminal, `npm start` in another; power the board |
| Keep the host awake (macOS) | `caffeinate -dims` while the server runs |
| Change Wi-Fi | Edit `WIFI_SSID`, `WIFI_PASS` (and `MQTT_HOST` if the server's IP changed) in `include/secrets.h`, then `pio run -t upload` |
| Change comfort settings | Edit `include/config.h`, then reflash |
| Change the home location | Edit `LAT`, `LON` in `server/.env`, restart the server |
| Turn on the dashboard password | Set `DASHBOARD_PASS` in `server/.env` and restart; the dashboard then listens on all interfaces instead of localhost only |
| Back up data | Stop the server and copy `server/homesense.db` |
| Phone alerts | Set `NTFY_TOPIC` in `server/.env` to a long random name and subscribe to it in the ntfy app |
