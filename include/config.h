// HomeSense settings that are safe to commit. Credentials go in secrets.h (git-ignored).
#pragma once
#include <Arduino.h>

#define DEVICE_ID "homesense-01"          // also used in MQTT topics: homesense/<id>/...

// Timing
const uint32_t SENSE_PERIOD_MS   = 5000;          // local reading for display + comfort logic
const uint32_t PUBLISH_PERIOD_MS = 60000;         // one telemetry message per minute
const uint32_t WIFI_STACK_RESET_MS = 5UL * 60 * 1000;  // restart Wi-Fi if down this long
const uint32_t OUTDOOR_STALE_MS  = 60UL * 60 * 1000;   // hide outdoor temp if older than 1 h
const int      WDT_TIMEOUT_S     = 60;            // reboot if loop() hangs this long

// Calibration: set after comparing with a reference thermometer (board heat reads high)
const float TEMP_OFFSET_F = 0.0f;

// Comfort rule: pot picks the target, comfortable = target +/- half band
const float TARGET_MIN_F = 64.0f, TARGET_MAX_F = 82.0f;   // all temperatures in °F
const float COMFORT_HALF_BAND_F = 4.0f;
const float HYSTERESIS_F = 1.0f;                  // must come this far back inside the band
const uint32_t ALERT_AFTER_MS  = 10UL * 60 * 1000;  // out of band this long -> alert
const uint32_t ALERT_REPEAT_MS = 5UL * 60 * 1000;   // re-beep while alert stays on
const uint32_t SNOOZE_MS       = 30UL * 60 * 1000;  // button 1 silences the buzzer

// Rapid change (windows are counted in publish samples, i.e. minutes)
const float RAPID_TEMP_F = 4.0f;        const int RAPID_TEMP_WINDOW = 10;
const float RAPID_PRESSURE_HPA = 2.0f;  const int RAPID_PRESSURE_WINDOW = 60;

// Offline buffer: readings kept in RAM while MQTT is down (720 = 12 h at 1/min)
const int QUEUE_CAPACITY = 720;
