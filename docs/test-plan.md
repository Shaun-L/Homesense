# Test plan

How to check that a HomeSense build works, from the bench to a 72-hour run. Run the setup in the [README](../README.md) first. Serial output is at 115200 baud (`pio device monitor`).

## 1. Hardware bring-up

| # | Test | Steps | Pass when |
|---|---|---|---|
| H1 | Sensor | Power the board, watch serial | `BMP280 ok at 0x76`, and readings of roughly 60–85 °F and 950–1050 hPa |
| H2 | Display | Power on | OLED shows a face plus In / Out / Set / hPa |
| H3 | Knob | Turn the potentiometer end to end | "Set" moves from 64 to 82 °F in 1° steps |
| H4 | Buttons | Press button 2, then button 1 | Button 2 switches to the diagnostics page and back; button 1 logs `snooze` |
| H5 | LEDs | Set the target well above, near, and well below room temperature | Comfortable lights green; too hot or too cold lights yellow, and the face changes (red is for alerts, see C3) |
| H6 | Calibration | Place a reference thermometer next to the sensor for 15 min | Difference recorded; set `TEMP_OFFSET_F` in `include/config.h` if over 1 °F |

## 2. Comfort logic and alerts

| # | Test | Steps | Pass when |
|---|---|---|---|
| C1 | Leaving the band | Set the target more than 4 °F away from room temperature | State changes to hot or cold within one 5 s sample |
| C2 | Hysteresis | Move the target back to just inside the band | State only returns to comfy once 1 °F inside the band |
| C3 | Alert | Leave it out of band for 10 min | Red LED, buzzer beeps (high tone if hot, low if cold) and repeats every 5 min; `alert_on` event on the dashboard |
| C4 | Snooze | Press button 1 during an alert | Buzzer silent for 30 min; `snooze` event logged |
| C5 | Clear | Return the target to room temperature | `alert_off` event, face returns to comfy |
| C6 | Rapid change | Warm the sensor with your hand for a minute | `rapid_change` event (4 °F within 10 readings) |

## 3. Connectivity and data

| # | Test | Steps | Pass when |
|---|---|---|---|
| N1 | Connect | Start broker and server, reset the board | Serial shows `Wi-Fi up` and `MQTT connected`; dashboard shows Online |
| N2 | Telemetry | Wait 5 min | 5 new readings on the dashboard, health shows 0 missing |
| N3 | Outdoor temperature | After N1 | Serial shows `downlink: outdoor ... F`; the OLED "Out" value matches the dashboard |
| N4 | Server down | Stop the server and broker for 10 min, then restart them | Device keeps showing the face; queue count rises on the diagnostics page; after restart, `mqtt_connected` shows `queued` of about 10 and health shows 0 missing |
| N5 | Wi-Fi down | Turn the router or hotspot off for 6 min | Wi-Fi restart after 5 min (`wifi_resets` goes up); no readings lost after it returns |
| N6 | Power cycle | Unplug and replug the board | `boot` event with reason `poweron`; boot count goes up; status goes offline then online |
| N7 | Bad signature | Publish a fake message: `npx mqtt pub -h localhost -t homesense/homesense-01/telemetry -m '{"t_in_f":99}'` | Server logs a `bad_signature` event and does not store the reading |
| N8 | Weather failure | Disconnect the server machine from the internet for 20 min | `weather_error` events; the device keeps the last outdoor value |

## 4. Reliability run (72 hours)

1. Flash the current firmware, start the broker and server, and keep the host awake: `caffeinate -dims` on macOS.
2. Record the start time and boot number from the dashboard.
3. Leave it untouched for 72 hours.
4. At the end, record from the device-health panel: received, expected, missing, coverage, every gap over 2.5 minutes, the boot count, `dropped` and `wifi_resets`.
5. For each gap, find the cause in the event log (`offline`, `mqtt_connected` with `offline_s` and `queued`, `boot` with its reset reason).

**Pass:** at least 99 % coverage, no unexplained reboots, `dropped` = 0.

## 5. Power

Put a USB power meter between the power adapter and the board. Record the average current over at least 2 minutes with Wi-Fi connected, and the peak during a transmission (once a minute). Compare with the predicted 70 mA average.
