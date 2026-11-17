// Local MQTT broker for bench testing only: no password, no TLS. Use HiveMQ Cloud for real runs.
// Run: node local-broker.js   (from the server/ folder, after npm install)
const aedes = require("aedes")();
const server = require("net").createServer(aedes.handle);
const PORT = 1883;

server.listen(PORT, "0.0.0.0", () => console.log(`MQTT broker listening on port ${PORT}`));
aedes.on("client", (c) => console.log(`client connected: ${c.id}`));
aedes.on("clientDisconnect", (c) => console.log(`client disconnected: ${c.id}`));
