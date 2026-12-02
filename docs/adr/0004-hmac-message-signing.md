# 0004: HMAC-SHA256 message signing (ATECC608A later)

**Status:** Accepted, to be replaced by ATECC608A signing

## Context

Anyone who can publish to the broker could send fake readings, or send the device a fake outdoor temperature. The kit has an ATECC608A secure element, but using it for signing means permanently locking its configuration, which the course said not to do before Lab 6.

## Decision

Sign every message with HMAC-SHA256 using a shared 256-bit key: `DEVICE_HMAC_KEY` in `include/secrets.h` on the device and `HOMESENSE_HMAC_KEY` in `server/.env`. A message is the JSON body, a newline, and the hex signature.

- The server rejects any message with a bad signature and logs a `bad_signature` event.
- The device rejects a downlink with a bad signature, a timestamp older than the last one it accepted, or a timestamp more than 30 minutes from the current time (replay protection).

## Consequences

- Fake or modified messages are rejected in both directions.
- The key sits in the ESP32's flash, so anyone with physical access to the board could read it. The ATECC608A would keep a private key inside the chip where it cannot be read out.
- The device and server must hold the same key. A mismatch shows up as `bad_signature` events.
- Messages are signed but not encrypted. Confidentiality needs TLS (see ADR 0007).
