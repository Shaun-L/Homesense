# 0002: Outdoor temperature from Open-Meteo instead of an outdoor sensor

**Status:** Accepted

## Context

HomeSense compares indoor and outdoor temperature. We could add a second, outdoor sensor (wired through a window, or a second device), or use a weather service for the home's location. The project brief was a smart home monitor with no extra parts.

## Decision

The server fetches the current temperature and a 6-hour forecast from the Open-Meteo API every 15 minutes, using the home's latitude and longitude (`LAT`, `LON` in `server/.env`). It stores the value and sends it to the device in a signed, retained downlink message.

## Consequences

- No extra hardware, wiring through windows, or weatherproofing.
- Free, with no account or API key needed for non-commercial use. Open-Meteo asks for attribution, which the dashboard shows.
- The value describes the area, not the spot outside the window, so it does not reflect sun on a wall or a nearby AC unit.
- It depends on the server having internet access. If a fetch fails, the server retries after 60 s, and the device keeps the last value and hides it after 1 hour.
- The 6-hour forecast lets the device warn ahead of a hot or cold spell, which a local sensor could not.
