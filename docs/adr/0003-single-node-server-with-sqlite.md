# 0003: One Node.js server with SQLite instead of Node-RED, InfluxDB and Grafana

**Status:** Accepted (changed from the proposal)

## Context

The proposal planned Node-RED for ingest, InfluxDB for storage and Grafana for the dashboard. That is three services to install, configure and keep running for one device, and Grafana could not easily show our device-health numbers (coverage computed from boot and sequence numbers).

## Decision

Write one Node.js 22 service (`server/server.js`) that subscribes to MQTT, verifies signatures, stores data in SQLite using Node's built-in `node:sqlite`, fetches the weather, and serves the dashboard (`server/dashboard.html`) with Chart.js and server-sent events for live updates.

## Consequences

- One process and two npm dependencies (`mqtt`, plus `aedes` for the optional local broker). Setup is `npm install` and `npm start`.
- Health tracking (received, missing, coverage, gaps) is a few SQL queries over the `readings` table.
- `node:sqlite` is still marked experimental in Node 22, so the start script hides that warning. Node 22.5 or newer is required.
- SQLite is fine for one or a hundred devices; a larger fleet would need a proper time-series database (see the production readiness review in the final report).
