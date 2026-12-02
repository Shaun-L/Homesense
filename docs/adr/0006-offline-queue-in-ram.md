# 0006: 12-hour offline queue in RAM

**Status:** Accepted (flash-backed queue is future work)

## Context

When Wi-Fi, the broker or the server is down, readings would be lost. We could keep them in RAM or in flash.

## Decision

Keep up to 720 readings (12 hours at one per minute) in a RAM ring buffer and resend them oldest-first after reconnecting. Each reading carries a boot count (stored in NVS) and a sequence number, so the server stores each one once even if it arrives twice, and can count what is missing. If the buffer fills, the oldest reading is dropped and counted in `drop`.

## Consequences

- Short outages (laptop sleep, router reboot) lose no data; readings arrive late.
- About 23 KB of RAM (720 × 32-byte readings), well within the ESP32's free memory.
- No flash wear.
- A power cut or reboot during an outage loses whatever is queued. Storing the queue in flash would fix that.
