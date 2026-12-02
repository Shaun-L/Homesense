# 0005: Comfort rule and alerts run on the device

**Status:** Accepted

## Context

The occupant needs to know when the home is getting uncomfortable even if Wi-Fi or the server is down. The rule could run on the server (easier to change) or on the device (works offline).

## Decision

The device decides comfort itself. The knob sets a target from 64 to 82 °F. Comfortable means within ±4 °F of the target, with 1 °F of hysteresis so the state does not flicker at the edge. After 10 minutes outside the band the buzzer sounds, and repeats every 5 minutes. Button 1 snoozes for 30 minutes. The OLED shows a face for the state (comfy, hot, cold, alarmed). All values are in `include/config.h`.

## Consequences

- Alerts keep working with no network at all.
- Changing the rule needs a reflash. That is acceptable for a single device; a fleet would need over-the-air updates.
- The server still receives the comfort state and alert flags in each reading, so the dashboard shows the same thing the device does.
