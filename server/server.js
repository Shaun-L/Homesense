// HomeSense server: MQTT -> verify signature -> SQLite, Open-Meteo weather -> signed downlink,
// and a password-protected web dashboard. Run: npm start (reads settings from .env)
const http = require("node:http");
const fs = require("node:fs");
const path = require("node:path");
const crypto = require("node:crypto");
const { DatabaseSync } = require("node:sqlite");
const mqtt = require("mqtt");

const env = (k, d) => process.env[k] || d;
const KEY = env("HOMESENSE_HMAC_KEY");
const DASH_USER = env("DASHBOARD_USER", "admin"), DASH_PASS = env("DASHBOARD_PASS");
if (!KEY) {
  console.error("Set HOMESENSE_HMAC_KEY in server/.env (see .env.example)");
  process.exit(1);
}
// No dashboard password: allow it for local testing, but only from this computer
const HOST = DASH_PASS ? "0.0.0.0" : "127.0.0.1";
if (!DASH_PASS) console.warn("DASHBOARD_PASS is empty: login disabled, dashboard only reachable from this computer");
const DEVICE = env("DEVICE_ID", "homesense-01");
const LAT = Number(env("LAT", "33.6846")), LON = Number(env("LON", "-117.8265"));
const HEAT_F = Number(env("HEAT_ALERT_F", "90")), COLD_F = Number(env("COLD_ALERT_F", "45"));
const PORT = Number(env("PORT", "8080"));
const NTFY_TOPIC = env("NTFY_TOPIC", "");          // optional phone push via ntfy.sh
const WEATHER_PERIOD_MS = 15 * 60 * 1000;
const now = () => Math.floor(Date.now() / 1000);

// ---- storage ----
const db = new DatabaseSync(path.join(__dirname, "homesense.db"));
db.exec(`
  CREATE TABLE IF NOT EXISTS readings (
    dev TEXT, boot INTEGER, seq INTEGER, ts INTEGER, recv_ts INTEGER,
    t_in_f REAL, p_hpa REAL, target_f REAL, comfort TEXT, alert INTEGER, sensor_ok INTEGER,
    rssi INTEGER, heap INTEGER, q INTEGER, dropped INTEGER, wifi_resets INTEGER,
    PRIMARY KEY (dev, boot, seq));
  CREATE INDEX IF NOT EXISTS readings_ts ON readings (dev, ts);
  CREATE TABLE IF NOT EXISTS events (id INTEGER PRIMARY KEY, dev TEXT, ts INTEGER, event TEXT, detail TEXT);
  CREATE TABLE IF NOT EXISTS outdoor (ts INTEGER PRIMARY KEY, temp_f REAL, wx TEXT);
`);
const insertReading = db.prepare(`INSERT OR IGNORE INTO readings VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)`);
const insertEventStmt = db.prepare(`INSERT INTO events (dev, ts, event, detail) VALUES (?,?,?,?)`);
const insertOutdoor = db.prepare(`INSERT OR REPLACE INTO outdoor VALUES (?,?,?)`);

// ---- live updates to open dashboards (server-sent events) ----
const streams = new Set();
function broadcast(type, data) {
  const msg = `event: ${type}\ndata: ${JSON.stringify(data)}\n\n`;
  for (const res of streams) res.write(msg);
}

function logEvent(event, detail = {}, ts = now()) {
  insertEventStmt.run(DEVICE, ts, event, JSON.stringify(detail));
  broadcast("event", { ts, event, detail });
  console.log(new Date(ts * 1000).toISOString(), event, JSON.stringify(detail));
}

async function notify(text) {
  if (!NTFY_TOPIC) return;
  try { await fetch(`https://ntfy.sh/${NTFY_TOPIC}`, { method: "POST", body: text }); }
  catch (e) { console.error("notify failed:", e.message); }
}

// ---- message signing: "<json body>\n<hex HMAC-SHA256(body)>", same as the firmware ----
const hmac = (body) => crypto.createHmac("sha256", KEY).update(body).digest("hex");
const sign = (body) => `${body}\n${hmac(body)}`;
function verify(text) {
  const nl = text.lastIndexOf("\n");
  if (nl < 0) return null;
  const body = text.slice(0, nl), sig = text.slice(nl + 1).trim(), expected = hmac(body);
  if (sig.length !== expected.length || !crypto.timingSafeEqual(Buffer.from(sig), Buffer.from(expected))) return null;
  try { return JSON.parse(body); } catch { return null; }
}

// ---- MQTT ----
const client = mqtt.connect(env("MQTT_URL", "mqtt://localhost:1883"), {
  username: env("MQTT_USER"),
  password: env("MQTT_PASS"),
  clientId: `homesense-server-${crypto.randomBytes(3).toString("hex")}`,
  reconnectPeriod: 5000,
});
client.on("connect", () => {
  console.log("MQTT connected");
  client.subscribe(`homesense/${DEVICE}/+`, { qos: 1 });
});
client.on("error", (e) => console.error("MQTT error:", e.message));

client.on("message", (topic, buf, packet) => {
  const kind = topic.split("/")[2];
  if (kind === "downlink") return;                // our own messages
  const p = verify(buf.toString());
  if (!p) { logEvent("bad_signature", { topic }); return; }
  const recv = now();

  if (kind === "telemetry") {
    const ts = p.ts > 1700000000 ? p.ts : recv;   // device clock not synced yet: use arrival time
    insertReading.run(DEVICE, p.boot, p.seq, ts, recv, p.t_in_f, p.p_hpa, p.target_f, p.comfort,
      p.alert ? 1 : 0, p.sensor_ok ? 1 : 0, p.rssi, p.heap, p.q, p.drop, p.wifi_resets);
    broadcast("reading", { ts, t_in_f: p.t_in_f, p_hpa: p.p_hpa, target_f: p.target_f, comfort: p.comfort, alert: p.alert });
  } else if (kind === "event") {
    const { dev, event, ts, ...detail } = p;
    logEvent(event, detail, ts > 1700000000 ? ts : recv);
    if (event === "alert_on") notify(`HomeSense: room is ${detail.comfort} (${detail.t_in_f} °F)`);
    if (event === "rapid_change") notify(`HomeSense: rapid change, now ${detail.t_in_f} °F`);
  } else if (kind === "status" && !packet.retain) {   // retained copy is old news after a restart
    logEvent(p.online ? "online" : "offline", { boot: p.boot });
    if (p.online) sendDownlink();
    else notify("HomeSense device went offline");
  }
});

// ---- outdoor weather for the home's coordinates ----
let weather = null, lastWx = "", weatherRetry = null;
const hourLabel = (iso) => { const h = Number(iso.slice(11, 13)); return `${h % 12 || 12}${h < 12 ? "a" : "p"}`; };

async function updateWeather() {
  const url = `https://api.open-meteo.com/v1/forecast?latitude=${LAT}&longitude=${LON}` +
    `&current=temperature_2m&hourly=temperature_2m&temperature_unit=fahrenheit&forecast_hours=6&timezone=auto`;
  try {
    const r = await fetch(url);
    if (!r.ok) throw new Error(`HTTP ${r.status}`);
    const w = await r.json();
    const forecast = w.hourly.time.map((t, i) => ({ time: t, temp_f: w.hourly.temperature_2m[i] }));
    const hot = forecast.find((h) => h.temp_f >= HEAT_F), cold = forecast.find((h) => h.temp_f <= COLD_F);
    // short note for the OLED (10 characters fit); the dashboard shows the full forecast
    const wx = hot ? `Hot ${Math.round(hot.temp_f)}F ${hourLabel(hot.time)}` : cold ? `Cold ${Math.round(cold.temp_f)}F` : "";
    weather = { out_f: w.current.temperature_2m, wx, forecast, fetched: now() };
    insertOutdoor.run(now(), weather.out_f, wx);
    if (wx && wx !== lastWx) { logEvent("weather_headsup", { wx }); notify(`HomeSense weather heads-up: ${wx}`); }
    lastWx = wx;
    sendDownlink();
    broadcast("weather", weather);
  } catch (e) {
    console.error("weather fetch failed:", e.message);
    logEvent("weather_error", { error: e.cause?.code || e.message });
    clearTimeout(weatherRetry);
    weatherRetry = setTimeout(updateWeather, 60 * 1000);   // don't wait 15 min after a hiccup
  }
}

function sendDownlink() {
  if (!weather || !client.connected) return;
  const body = JSON.stringify({ out_f: Math.round(weather.out_f * 10) / 10, ts: now(), wx: weather.wx });
  // retained, so a rebooting device gets the latest value as soon as it subscribes
  client.publish(`homesense/${DEVICE}/downlink`, sign(body), { qos: 1, retain: true });
}

// ---- dashboard API ----
function summary(since) {
  const latest = db.prepare(`SELECT * FROM readings WHERE dev=? ORDER BY ts DESC LIMIT 1`).get(DEVICE) || null;
  const status = db.prepare(`SELECT event, ts FROM events WHERE dev=? AND event IN ('online','offline') ORDER BY id DESC LIMIT 1`).get(DEVICE);
  // expected vs received: within each boot, sequence numbers should have no holes
  const boots = db.prepare(`SELECT boot, MIN(seq) lo, MAX(seq) hi, COUNT(*) n FROM readings
                            WHERE dev=? AND ts>=? GROUP BY boot ORDER BY boot`).all(DEVICE, since);
  const received = boots.reduce((s, b) => s + b.n, 0);
  const expected = boots.reduce((s, b) => s + (b.hi - b.lo + 1), 0);
  // gaps: more than 2.5 min between consecutive readings
  const times = db.prepare(`SELECT ts FROM readings WHERE dev=? AND ts>=? ORDER BY ts`).all(DEVICE, since).map((r) => r.ts);
  const gaps = [];
  for (let i = 1; i < times.length; i++) {
    if (times[i] - times[i - 1] > 150) gaps.push({ from: times[i - 1], to: times[i], minutes: Math.round((times[i] - times[i - 1]) / 60) });
  }
  const span = times.length ? times[times.length - 1] - times[0] : 0;
  return {
    latest, weather, status: status || null, now: now(),
    health: {
      received, expected, missing: expected - received, boots: boots.length,
      coverage: span ? Math.min(1, received / (span / 60 + 1)) : null,
      gaps: gaps.slice(-20).reverse(),
    },
  };
}

const page = path.join(__dirname, "dashboard.html");
function authorized(req) {
  if (!DASH_PASS) return true;
  const [scheme, b64] = (req.headers.authorization || "").split(" ");
  if (scheme !== "Basic" || !b64) return false;
  const digest = (s) => crypto.createHash("sha256").update(s).digest();
  return crypto.timingSafeEqual(digest(Buffer.from(b64, "base64").toString()), digest(`${DASH_USER}:${DASH_PASS}`));
}
const sendJson = (res, data) => { res.writeHead(200, { "Content-Type": "application/json" }); res.end(JSON.stringify(data)); };

http.createServer((req, res) => {
  if (!authorized(req)) {
    res.writeHead(401, { "WWW-Authenticate": 'Basic realm="HomeSense"' });
    return res.end("Login required");
  }
  const url = new URL(req.url, "http://localhost");
  const hours = Math.min(Number(url.searchParams.get("hours")) || 24, 24 * 14);
  const since = now() - hours * 3600;
  switch (url.pathname) {
    case "/":
      res.writeHead(200, { "Content-Type": "text/html; charset=utf-8" });
      return res.end(fs.readFileSync(page));
    case "/api/readings":
      return sendJson(res, db.prepare(`SELECT ts, t_in_f, p_hpa, target_f, comfort, alert FROM readings
                                       WHERE dev=? AND ts>=? ORDER BY ts`).all(DEVICE, since));
    case "/api/outdoor":
      return sendJson(res, db.prepare(`SELECT ts, temp_f FROM outdoor WHERE ts>=? ORDER BY ts`).all(since));
    case "/api/events":
      return sendJson(res, db.prepare(`SELECT ts, event, detail FROM events WHERE dev=? ORDER BY id DESC LIMIT 100`)
        .all(DEVICE).map((e) => ({ ...e, detail: JSON.parse(e.detail) })));
    case "/api/summary":
      return sendJson(res, summary(since));
    case "/api/stream":
      res.writeHead(200, { "Content-Type": "text/event-stream", "Cache-Control": "no-cache", Connection: "keep-alive" });
      res.write(": connected\n\n");
      streams.add(res);
      req.on("close", () => streams.delete(res));
      return;
    default:
      res.writeHead(404);
      return res.end("Not found");
  }
}).listen(PORT, HOST, () => console.log(`Dashboard on http://localhost:${PORT}`));

logEvent("server_start", { lat: LAT, lon: LON });
updateWeather();
setInterval(updateWeather, WEATHER_PERIOD_MS);
setInterval(() => broadcast("ping", now()), 30000);   // keeps proxies from closing idle streams
