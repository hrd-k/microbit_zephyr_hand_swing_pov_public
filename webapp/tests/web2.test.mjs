import assert from "node:assert/strict";
import { EXAMPLES, toDocument, parseDocument } from "../bitmap-core.js";
import { crc32, encodeFrame, parseResponse, parseDiagnostic, Web2Serial, WEB2_STATUS as S, WEB2_TRACE_LIMIT } from "../web2-serial.js";

const line = encodeFrame(7, EXAMPLES.ROBOT_FACE);
assert.match(line, /^@V2,7,16,13,[0-9a-f]{64},[0-9a-f]{8}\n$/);
const body = line.slice(1, line.lastIndexOf(","));
assert.equal(line.trim().slice(-8), crc32(body).toString(16).padStart(8, "0"));
assert.deepEqual(parseResponse("@V2,7,ACK,RECEIVED\n"), { sequence:7, status:S.RECEIVED });
assert.deepEqual(parseResponse("@V2,7,ACK,PUBLISHED,3\n"), { sequence:7, status:S.PUBLISHED, publication:3 });
assert.deepEqual(parseResponse("@V2,7,NACK,BITMAP\n"), { sequence:7, status:S.REJECTED, reason:"BITMAP" });
assert.deepEqual(parseResponse("@V2,0,ACK,READY,WEB2_RXFIX,112\n"), { sequence:0, status:S.DEVICE_READY, identity:"WEB2_RXFIX", lineMax:112 });
const captured = "# PUB_H3C_P5_ACTIVE epoch=2 phase=3 direction=1 updates=4 display_us=30@V2,0,ACK,READY,WEB2_RXFIX,112\n";
assert.deepEqual(parseResponse(captured), { sequence:0, status:S.DEVICE_READY, identity:"WEB2_RXFIX", lineMax:112 });
assert.deepEqual(parseResponse("# diag@V2,7,ACK,RECEIVED\n"), { sequence:7, status:S.RECEIVED });
assert.deepEqual(parseResponse("# diag@V2,7,ACK,PUBLISHED,3\n"), { sequence:7, status:S.PUBLISHED, publication:3 });
for (const invalid of [
  "@V2,0,ACK,READY,OTHER,112\n", "@V2,0,ACK,READY,WEB2_RXFIX\n",
  "@V2,0,ACK,READY,WEB2_RXFIX,112,junk\n", "@V2,7,ACK,RECEIVED,junk\n",
  "@V2,7,ACK,PUBLISHED\n", "@V2,7,NACK,bad\n",
  "# x@V2,7,ACK,RECEIVED@V2,7,ACK,PUBLISHED,2\n"
]) assert.equal(parseResponse(invalid), null);
assert.equal(parseResponse("# diagnostic"), null);
assert.deepEqual(parseDiagnostic("# WEB2_RX_STATS bytes=184 lines=3 errors=0 overflow_lines=0 dropped_bytes=0 checksum=0 framing=0 uart_errors=0"), { kind:"RX_STATS", bytes:184, lines:3, errors:0, overflow:0, dropped:0, checksum:0, framing:0, uartErrors:0 });
assert.equal(parseDiagnostic("# WEB2_RX_STATS bytes=bad"), null);
assert.deepEqual(parseDiagnostic("# WEB2_SESSION boot=0x0000000000001234 uptime_ms=17 recovery=certified_replay"), { kind:"SESSION", boot:"0x0000000000001234", uptimeMs:17, recovery:"certified_replay" });
assert.deepEqual(parseDiagnostic("# WEB2_PIPE seq=1 pending=1 submitted=1 sync_ok=1 controller_sync=1 epoch=3 mailbox=2/3/3 staged=2/3/3 active=0/0/0 publication=0 action=0 blocked=full_cycle_boundary"), { kind:"PIPELINE", sequence:1, pending:1, submitted:1, syncOk:1, controllerSync:1, epoch:3, blocked:"full_cycle_boundary" });
assert.deepEqual(parseDiagnostic("# WEB2_SUBMIT seq=1 epoch=3 status=OK reason=first_bootstrap"), { kind:"SUBMIT", sequence:1, epoch:3, status:"OK", reason:"first_bootstrap" });
assert.deepEqual(parseDiagnostic("# PUB_H3C_P2_QEB sample=7 event_seq=0 epoch=2 event=0 interval=0 period=0 quality=0 sync=-1 transition=0 pub_reason=1 qeb_reason=sync_lost fault=0 report_drops=0"), { kind:"SENSOR_SYNC", epoch:2, quality:0, sync:-1, transition:0, publicationReason:1 });
assert.deepEqual(parseDocument(JSON.stringify(toDocument(EXAMPLES.FRAME))).frames[0].columns, EXAMPLES.FRAME);

const events = [], writes = [];
let client;
const writer = {
  write: async bytes => {
    const text = new TextDecoder().decode(bytes); writes.push(text);
    if (text === "@V2,0,HELLO\n") client.handleLine("@V2,0,ACK,READY,WEB2_RXFIX,112\n");
  }, releaseLock() {}
};
const fakePort = { open:async()=>{}, writable:{ getWriter:()=>writer }, readable:{ getReader:()=>({ read:()=>new Promise(()=>{}), cancel:async()=>{}, releaseLock(){} }) }, close:async()=>{} };
client = new Web2Serial({ requestPort:async()=>fakePort }, event=>events.push(event), 15);
await client.connect();
assert.deepEqual(events.filter(e=>!["RAW", S.TX_ATTEMPTED, S.TX_COMPLETED].includes(e.status)).slice(0, 2).map(e=>e.status), [S.PORT_OPEN, S.DEVICE_READY]);
assert.ok(events.some(e=>e.status === S.TX_ATTEMPTED && e.phase === "handshake"));
assert.ok(events.some(e=>e.status === S.TX_COMPLETED && e.phase === "handshake"));
client.consumeText("# fragmented diagnostic@V2,77,ACK,RE");
client.consumeText("CEIVED\n"); // complete framing works; unowned sequence remains ignored

writer.write = async bytes => {
  writes.push(new TextDecoder().decode(bytes));
  client.handleLine("@V2,1,ACK,RECEIVED\n");
  client.handleLine("@V2,1,ACK,PUBLISHED,9\n");
  await new Promise(resolve => setImmediate(resolve));
};
assert.equal((await client.send(EXAMPLES.FRAME)).status, S.RECEIVED);
const ordered = client.send(EXAMPLES.FRAME);
client.handleLine("# diag@V2,2,ACK,PUBLISHED,10\n"); // publication before receipt is rejected
client.handleLine("# diag@V2,99,ACK,RECEIVED\n"); // wrong sequence is ignored
client.handleLine("# diag@V2,2,ACK,RECEIVED\n");
client.handleLine("# diag@V2,2,ACK,PUBLISHED,10\n");
assert.equal((await ordered).status, S.RECEIVED);
writer.write = async bytes => { writes.push(new TextDecoder().decode(bytes)); client.handleLine("@V2,3,ACK,RECEIVED\n"); };
assert.equal((await client.send(EXAMPLES.FRAME)).status, S.RECEIVED);
await new Promise(resolve => setTimeout(resolve, 20));
assert.ok(!events.some(e => e.sequence === 3 && e.status === S.TIMEOUT));
client.handleLine("@V2,3,ACK,PUBLISHED,11\n");
writer.write = async bytes => writes.push(new TextDecoder().decode(bytes));
await assert.rejects(client.send(EXAMPLES.FRAME), /timeout/);
const disconnected = client.send(EXAMPLES.FRAME);
await new Promise(resolve => setImmediate(resolve));
const disconnectAssertion = assert.rejects(disconnected, /disconnected/);
await client.disconnect(); await disconnectAssertion;
for (const status of [S.RECEIVED, S.PUBLISHED, S.TIMEOUT, S.DISCONNECTED])
  assert.ok(events.some(event=>event.status === status));
assert.match(client.diagnosticTrace(), /TX_ATTEMPT @V2/);
assert.match(client.diagnosticTrace(), /TX_COMPLETE @V2/);
assert.match(client.diagnosticTrace(), /RX @V2/);
for (let i = 0; i < WEB2_TRACE_LIMIT + 20; i++) client.handleLine(`# diagnostic ${i}\n`);
assert.equal(client.diagnosticTrace().trimEnd().split("\n").length, WEB2_TRACE_LIMIT);
client.clearTrace(); assert.equal(client.diagnosticTrace(), "");

// A failed writer is distinct from a logged attempt and never becomes complete.
const failedEvents = [];
const failedWriter = { write:async()=>{ throw new Error("write_broken"); }, releaseLock(){} };
const failedPort = { open:async()=>{}, writable:{getWriter:()=>failedWriter},
  readable:{getReader:()=>({read:()=>new Promise(()=>{}),cancel:async()=>{},releaseLock(){}})}, close:async()=>{} };
const failedClient = new Web2Serial({requestPort:async()=>failedPort}, e=>failedEvents.push(e), 15);
await assert.rejects(failedClient.connect(), /write_broken/);
assert.ok(failedEvents.some(e=>e.status === S.WRITE_FAILED));
assert.ok(!failedEvents.some(e=>e.status === S.TX_COMPLETED));
assert.match(failedClient.diagnosticTrace(), /EVENT WRITE_FAILED .*write_broken/);

// Stream completion is an unexpected disconnect with a recorded read-loop cause.
const doneEvents = [];
const doneWriter = { write:async bytes => {
  if (new TextDecoder().decode(bytes) === "@V2,0,HELLO\n")
    queueMicrotask(()=>doneClient.handleLine("@V2,0,ACK,READY,WEB2_RXFIX,112\n"));
}, releaseLock(){} };
let reads = 0;
const donePort = { open:async()=>{}, writable:{getWriter:()=>doneWriter},
  readable:{getReader:()=>({read:async()=>++reads === 1 ? {value:new Uint8Array(),done:false}:{done:true},cancel:async()=>{},releaseLock(){}})}, close:async()=>{} };
const doneClient = new Web2Serial({requestPort:async()=>donePort}, e=>doneEvents.push(e), 50);
await doneClient.connect();
await new Promise(resolve=>setImmediate(resolve));
assert.ok(doneEvents.some(e=>e.status === S.READ_ERROR && /serial_read_done/.test(e.error)));
assert.ok(doneEvents.some(e=>e.status === S.DISCONNECTED));
assert.match(doneClient.diagnosticTrace(), /EVENT READ_ERROR .*serial_read_done/);
assert.match(doneClient.diagnosticTrace(), /EVENT DISCONNECTED/);

// RX silence is one bounded observation per silent interval and stops when
// the connection is closed.
const idleEvents = [];
let idleClient;
const idleWriter = { write:async bytes => {
  if (new TextDecoder().decode(bytes) === "@V2,0,HELLO\n")
    idleClient.handleLine("@V2,0,ACK,READY,WEB2_RXFIX,112\n");
}, releaseLock(){} };
const idlePort = { open:async()=>{}, writable:{getWriter:()=>idleWriter},
  readable:{getReader:()=>({read:()=>new Promise(()=>{}),cancel:async()=>{},releaseLock(){}})}, close:async()=>{} };
idleClient = new Web2Serial({requestPort:async()=>idlePort}, e=>idleEvents.push(e), 50, 5);
await idleClient.connect();
await new Promise(resolve=>setTimeout(resolve, 14));
assert.ok(idleEvents.some(e=>e.status === S.RX_IDLE && e.idleMs >= 5));
assert.equal(idleEvents.filter(e=>e.status === S.RX_IDLE).length, 1);
assert.match(idleClient.diagnosticTrace(), /EVENT RX_IDLE idleMs=/);
await idleClient.disconnect();
console.log("PASS: WEB2 receipt/publication separation, stationary wait, diagnostics, bounded trace, reconnect states, and WEB1 v1 compatibility");
