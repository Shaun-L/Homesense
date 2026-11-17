// Node-RED function nodes for HomeSense message signing.
// In each function node: Setup tab -> Modules -> add module "crypto" as variable "crypto".
// Set the env var HOMESENSE_HMAC_KEY to the same string as DEVICE_HMAC_KEY in secrets.h.
// Every message is "<json body>\n<hex HMAC-SHA256(body)>".

// ---- 1. "verify" (wire after an mqtt-in node on homesense/+/telemetry, /event, /status) ----
const KEY = env.get("HOMESENSE_HMAC_KEY");
const text = msg.payload.toString();
const nl = text.lastIndexOf("\n");
if (nl < 0) { node.warn("unsigned message on " + msg.topic); return null; }
const body = text.slice(0, nl), sig = text.slice(nl + 1).trim();
const expected = crypto.createHmac("sha256", KEY).update(body).digest("hex");
if (sig.length !== expected.length ||
    !crypto.timingSafeEqual(Buffer.from(sig), Buffer.from(expected))) {
  node.warn("bad signature on " + msg.topic);
  return null;
}
msg.payload = JSON.parse(body);
return msg;

// ---- 2. "sign downlink" (input: msg.payload = { out_f: 65.1, wx: "Heat 93F 3pm" }) ----
// const KEY = env.get("HOMESENSE_HMAC_KEY");
// const body = JSON.stringify({ out_f: msg.payload.out_f, ts: Math.floor(Date.now() / 1000), wx: msg.payload.wx || "" });
// msg.payload = body + "\n" + crypto.createHmac("sha256", KEY).update(body).digest("hex");
// msg.topic = "homesense/homesense-01/downlink";
// return msg;
