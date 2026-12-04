import { validateColumns } from "./bitmap-core.js";

export const WEB2_BAUD = 115200;
export const WEB2_TIMEOUT_MS = 8000;
export const WEB2_TRACE_LIMIT = 1000;
export const WEB2_RX_IDLE_MS = 5000;
export const WEB2_STATUS = Object.freeze({
  PORT_OPEN:"PORT_OPEN", DEVICE_READY:"DEVICE_READY", RECEIVED:"RECEIVED",
  BEGIN:"BEGIN", FRAME:"FRAME",
  PUBLISHED:"PUBLISHED", SAVED:"SAVED", REJECTED:"REJECTED", TIMEOUT:"TIMEOUT",
  DISCONNECTED:"DISCONNECTED", TX_ATTEMPTED:"TX_ATTEMPTED",
  TX_COMPLETED:"TX_COMPLETED", WRITE_FAILED:"WRITE_FAILED", READ_ERROR:"READ_ERROR",
  RX_IDLE:"RX_IDLE"
});

export function parseDiagnostic(line) {
  const text = String(line).replace(/[\r\n]+$/, "");
  let m = /# WEB2_SESSION boot=(0x[0-9a-fA-F]+) uptime_ms=(\d+) recovery=([a-z_]+)/.exec(text);
  if (m) return { kind:"SESSION", boot:m[1], uptimeMs:+m[2], recovery:m[3] };
  m = /# WEB2_RX_STATS bytes=(\d+) lines=(\d+) errors=(\d+) overflow_lines=(\d+) dropped_bytes=(\d+) checksum=(\d+) framing=(\d+) uart_errors=(\d+)/.exec(text);
  if (m) return { kind:"RX_STATS", bytes:+m[1], lines:+m[2], errors:+m[3], overflow:+m[4], dropped:+m[5], checksum:+m[6], framing:+m[7], uartErrors:+m[8] };
  if (text.includes("# PUB_H3C_P5_ACTIVE")) {
    const value = key => { const found = new RegExp(`(?:^| )${key}=(\\d+)`).exec(text); return found ? +found[1] : null; };
    const epoch = value("epoch"), updates = value("updates"), accepted = value("accepted"), misses = value("misses"), faults = value("faults");
    if ([epoch, updates, accepted, misses, faults].every(v => v !== null)) return { kind:"ACTIVE", epoch, updates, accepted, misses, faults };
  }
  m = /# PUB_H3C_P2_QEB .*quality=(-?\d+) sync=(-?\d+) transition=(-?\d+) .*pub_reason=(\d+)/.exec(text);
  if (m) {
    const epochMatch = /(?:^| )epoch=(\d+)/.exec(text);
    return { kind:"SENSOR_SYNC", epoch:epochMatch ? +epochMatch[1] : null,
      quality:+m[1], sync:+m[2], transition:+m[3], publicationReason:+m[4] };
  }
  m = /# WEB2_PIPE seq=(\d+) pending=(\d+) submitted=(\d+) sync_ok=(\d+) controller_sync=(\d+) epoch=(\d+).* blocked=([a-z_]+)/.exec(text);
  if (m) return { kind:"PIPELINE", sequence:+m[1], pending:+m[2], submitted:+m[3],
    syncOk:+m[4], controllerSync:+m[5], epoch:+m[6], blocked:m[7] };
  m = /# WEB2_SUBMIT seq=(\d+) epoch=(\d+) status=([A-Z]+) reason=([a-z_]+)/.exec(text);
  if (m) return { kind:"SUBMIT", sequence:+m[1], epoch:+m[2], status:m[3], reason:m[4] };
  return null;
}

export function crc32(text) {
  const bytes = new TextEncoder().encode(text); let crc = 0xffffffff;
  for (const byte of bytes) {
    crc ^= byte;
    for (let bit = 0; bit < 8; bit++) crc = (crc >>> 1) ^ ((crc & 1) ? 0xedb88320 : 0);
  }
  return (crc ^ 0xffffffff) >>> 0;
}

export function encodeFrame(sequence, columns) {
  if (!Number.isInteger(sequence) || sequence < 1 || sequence > 0xffffffff) throw new Error("sequence が不正です。");
  const payload = validateColumns(columns).map(v => v.toString(16).padStart(4, "0")).join("");
  const body = `V2,${sequence},16,13,${payload}`;
  return `@${body},${crc32(body).toString(16).padStart(8, "0")}\n`;
}

function crcHex(body) { return crc32(body).toString(16).padStart(8, "0"); }
export function animationTransactionCrc(frames, hold) {
  if (!Array.isArray(frames) || frames.length < 1 || frames.length > 4 || !Number.isInteger(hold) || hold < 1 || hold > 255) throw new Error("アニメーション範囲が不正です。");
  const bytes = [frames.length, hold];
  for (const frame of frames) for (const value of validateColumns(frame)) bytes.push(value & 255, value >>> 8);
  let crc = 0xffffffff;
  for (const byte of bytes) { crc ^= byte; for (let bit=0; bit<8; bit++) crc=(crc>>>1)^((crc&1)?0xedb88320:0); }
  return (crc ^ 0xffffffff) >>> 0;
}
export function encodeAnimation(sequence, frames, hold) {
  const tx = animationTransactionCrc(frames, hold), records=[];
  const line = body => `@${body},${crcHex(body)}\n`;
  records.push(line(`V3,${sequence},BEGIN,${frames.length},${hold}`));
  frames.forEach((frame,index) => records.push(line(`V3,${sequence},FRAME,${index},${validateColumns(frame).map(v=>v.toString(16).padStart(4,"0")).join("")}`)));
  records.push(line(`V3,${sequence},COMMIT,${tx.toString(16).padStart(8,"0")}`));
  return records;
}

export function parseResponse(line) {
  const text = String(line).replace(/[\r\n]+$/, "");
  let saved=/^@V([23]),(\d+),ACK,SAVED,(\d+)$/.exec(text);
  if(saved)return {protocol:+saved[1],sequence:+saved[2],status:WEB2_STATUS.SAVED,generation:+saved[3]};
  let phase = /^@V3,(\d+),ACK,BEGIN,(\d+),(\d+)$/.exec(text);
  if (phase) return { sequence:+phase[1], status:WEB2_STATUS.BEGIN,
    count:+phase[2], hold:+phase[3] };
  phase = /^@V3,(\d+),ACK,FRAME,(\d+)$/.exec(text);
  if (phase) return { sequence:+phase[1], status:WEB2_STATUS.FRAME,
    index:+phase[2] };
  let v3 = /^@V3,(\d+),ACK,(?:RECEIVED,\d+,\d+|PUBLISHED,(\d+),0)$/.exec(text);
  if (v3) return { sequence:+v3[1], status:v3[2] ? WEB2_STATUS.PUBLISHED : WEB2_STATUS.RECEIVED, ...(v3[2] ? {publication:+v3[2]} : {}) };
  v3 = /^@V3,(\d+),NACK,([A-Z][A-Z0-9_]*)$/.exec(text);
  if (v3) return { sequence:+v3[1], status:WEB2_STATUS.REJECTED, reason:v3[2] };
  const first = text.indexOf("@V2,");
  if (first < 0 || text.indexOf("@V2,", first + 1) >= 0) return null;
  const record = text.slice(first);
  let match = /^@V2,(\d+),ACK,RECEIVED$/.exec(record);
  if (match) {
    const sequence = strictUint32(match[1]);
    return sequence === null || sequence === 0 ? null : { sequence, status:WEB2_STATUS.RECEIVED };
  }
  match = /^@V2,(\d+),ACK,PUBLISHED,(\d+)$/.exec(record);
  if (match) {
    const sequence = strictUint32(match[1]), publication = strictUint32(match[2]);
    return sequence === null || sequence === 0 || publication === null || publication === 0 ? null :
      { sequence, status:WEB2_STATUS.PUBLISHED, publication };
  }
  match = /^@V2,(\d+),NACK,([A-Z][A-Z0-9_]*)$/.exec(record);
  if (match) {
    const sequence = strictUint32(match[1]);
    return sequence === null ? null : { sequence, status:WEB2_STATUS.REJECTED, reason:match[2] };
  }
  const ready = /^@V2,0,ACK,READY,(WEB2_RXFIX|WEB3_ANIM),112$/.exec(record);
  if (ready) return { sequence:0, status:WEB2_STATUS.DEVICE_READY, identity:ready[1], lineMax:112 };
  return null;
}

function strictUint32(text) {
  if (!/^(0|[1-9]\d{0,9})$/.test(text)) return null;
  const value = Number(text);
  return Number.isSafeInteger(value) && value <= 0xffffffff ? value : null;
}

export class Web2Serial {
  constructor(serial, onEvent = () => {}, timeoutMs = WEB2_TIMEOUT_MS, rxIdleMs = WEB2_RX_IDLE_MS) {
    this.serial = serial; this.onEvent = onEvent; this.timeoutMs = timeoutMs;
    this.port = null; this.reader = null; this.writer = null; this.sequence = 0;
    this.trace = []; this.pending = new Map(); this.readTask = null; this.readyPending = null; this.rxBuffered = "";
    this.animationAck = null; this.uploadActive = false;
    this.rxIdleMs = rxIdleMs; this.rxIdleTimer = null; this.lastRxAt = 0;
  }
  traceEvent(status, fields = {}) {
    const details = Object.entries(fields).map(([key, value]) => `${key}=${String(value).replace(/[\r\n]+/g, " ")}`).join(" ");
    const record = `${new Date().toISOString()} EVENT ${status}${details ? ` ${details}` : ""}`;
    this.trace.push(record); if (this.trace.length > WEB2_TRACE_LIMIT) this.trace.splice(0, this.trace.length - WEB2_TRACE_LIMIT);
  }
  emit(status, fields = {}, retain = false) {
    if (retain) this.traceEvent(status, fields);
    this.onEvent({ status, ...fields });
  }
  armRxIdle() {
    clearTimeout(this.rxIdleTimer); this.rxIdleTimer = null;
    if (!this.port || !(this.rxIdleMs > 0)) return;
    this.rxIdleTimer = setTimeout(() => {
      if (!this.port) return;
      const idleMs = this.lastRxAt ? Date.now() - this.lastRxAt : this.rxIdleMs;
      this.emit(WEB2_STATUS.RX_IDLE, { idleMs }, true);
    }, this.rxIdleMs);
  }
  log(direction, text) {
    const record = `${new Date().toISOString()} ${direction} ${text.trimEnd()}`;
    this.trace.push(record); if (this.trace.length > WEB2_TRACE_LIMIT) this.trace.splice(0, this.trace.length - WEB2_TRACE_LIMIT);
    this.onEvent({ status:"RAW", direction, record, diagnostic:direction === "RX" ? parseDiagnostic(text) : null });
  }
  async connect() {
    if (!this.serial?.requestPort) throw new Error("このブラウザーは Web Serial に対応していません。");
    this.port = await this.serial.requestPort(); await this.port.open({ baudRate:WEB2_BAUD });
    this.writer = this.port.writable.getWriter(); this.readTask = this.readLoop();
    this.lastRxAt = Date.now(); this.armRxIdle();
    this.onEvent({ status:WEB2_STATUS.PORT_OPEN });
    try { await this.handshake(); }
    catch (error) { await this.disconnect(); throw error; }
  }
  async disconnect() {
	const port = this.port; this.port = null;
    clearTimeout(this.rxIdleTimer); this.rxIdleTimer = null;
    for (const pending of this.pending.values()) { clearTimeout(pending.timer); if (!pending.received) pending.reject(new Error("disconnected")); }
    this.pending.clear();
    if (this.animationAck) { clearTimeout(this.animationAck.timer); this.animationAck.reject(new Error("disconnected")); this.animationAck = null; }
    this.uploadActive = false;
    try { await this.reader?.cancel(); } catch {}
    try { this.reader?.releaseLock(); } catch {} this.reader = null;
    try { this.writer?.releaseLock(); } catch {} this.writer = null;
    if (port) try { await port.close(); } catch {}
    if (this.readyPending) { clearTimeout(this.readyPending.timer); this.readyPending.reject(new Error("disconnected")); this.readyPending = null; }
	if (port) this.emit(WEB2_STATUS.DISCONNECTED, {}, true);
  }
	async writeLine(line, phase, sequence = 0) {
		this.log("TX_ATTEMPT", line);
		this.onEvent({ status:WEB2_STATUS.TX_ATTEMPTED, phase, sequence });
		try {
			await this.writer.write(new TextEncoder().encode(line));
			this.log("TX_COMPLETE", line);
			this.onEvent({ status:WEB2_STATUS.TX_COMPLETED, phase, sequence });
		} catch (error) {
			this.emit(WEB2_STATUS.WRITE_FAILED, { phase, sequence, error:String(error) }, true);
			throw error;
		}
	}
  async handshake() {
    if (!this.writer || !this.port) throw new Error("デバイスが切断されています。");
    const response = new Promise((resolve, reject) => {
      const timer = setTimeout(() => { this.readyPending = null; reject(new Error("device_ready_timeout")); this.onEvent({ status:WEB2_STATUS.TIMEOUT, phase:"handshake" }); }, this.timeoutMs);
      this.readyPending = { resolve, reject, timer };
    });
    response.catch(() => {});
	const line = "@V2,0,HELLO\n";
	try { await this.writeLine(line, "handshake"); }
    catch (error) { clearTimeout(this.readyPending?.timer); this.readyPending = null; throw error; }
    return response;
  }
  async send(columns) {
    if (!this.writer || !this.port) throw new Error("デバイスが切断されています。");
    if (this.uploadActive || this.pending.size) throw new Error("upload_busy");
    this.uploadActive = true;
    this.sequence = this.sequence === 0xffffffff ? 1 : this.sequence + 1;
	const sequence = this.sequence, line = encodeFrame(sequence, columns);
    const response = new Promise((resolve, reject) => {
      const timer = setTimeout(() => { this.pending.delete(sequence); reject(new Error("receipt_timeout")); this.onEvent({ sequence, status:WEB2_STATUS.TIMEOUT, phase:"receipt" }); }, this.timeoutMs);
      this.pending.set(sequence, { resolve, reject, timer, received:false });
    });
    response.catch(() => {});
	try { await this.writeLine(line, "frame", sequence); return await response; }
	catch (error) { const p = this.pending.get(sequence); if (p) clearTimeout(p.timer); this.pending.delete(sequence); throw error; }
    finally { this.uploadActive = false; }
  }
  waitAnimationAck(sequence, status, index = null) {
    if (this.animationAck) throw new Error("upload_busy");
    const promise = new Promise((resolve,reject) => {
      const timer=setTimeout(()=>{this.animationAck=null;reject(new Error("animation_ack_timeout"));this.onEvent({sequence,status:WEB2_STATUS.TIMEOUT,phase:"animation_ack"});},this.timeoutMs);
      this.animationAck={sequence,status,index,resolve,reject,timer};
    });
    promise.catch(()=>{}); return promise;
  }
  async sendAnimation(frames, hold) {
    if (!this.writer || !this.port) throw new Error("デバイスが切断されています。");
    if (this.uploadActive || this.pending.size) throw new Error("upload_busy");
    this.uploadActive = true;
    this.sequence = this.sequence === 0xffffffff ? 1 : this.sequence + 1;
    const sequence=this.sequence, lines=encodeAnimation(sequence,frames,hold);
    const response=new Promise((resolve,reject)=>{const timer=setTimeout(()=>{this.pending.delete(sequence);reject(new Error("receipt_timeout"));this.onEvent({sequence,status:WEB2_STATUS.TIMEOUT,phase:"animation"});},this.timeoutMs);this.pending.set(sequence,{resolve,reject,timer,received:false});});
    response.catch(()=>{});
    try {
      for (let i=0;i<lines.length;i++) {
        const final=i===lines.length-1;
        const ack=final ? response : this.waitAnimationAck(sequence,
          i===0 ? WEB2_STATUS.BEGIN : WEB2_STATUS.FRAME, i===0 ? null : i-1);
        await this.writeLine(lines[i],"animation",sequence);
        await ack;
      }
      return await response;
    }
    catch(error){const p=this.pending.get(sequence);if(p)clearTimeout(p.timer);this.pending.delete(sequence);throw error;}
    finally { if(this.animationAck){clearTimeout(this.animationAck.timer);this.animationAck=null;} this.uploadActive=false; }
  }
  handleLine(line) {
    this.lastRxAt = Date.now(); this.armRxIdle();
    this.log("RX", line); const event = parseResponse(line); if (!event) return;
    if (event.status === WEB2_STATUS.DEVICE_READY && this.readyPending) {
      this.onEvent(event);
      clearTimeout(this.readyPending.timer); const ready = this.readyPending; this.readyPending = null; ready.resolve(event); return;
    }
    if(event.status===WEB2_STATUS.SAVED||(event.status===WEB2_STATUS.REJECTED&&event.reason==="SAVE")){this.onEvent(event);return;}
    const p = this.pending.get(event.sequence); if (!p) return;
    if (this.animationAck && event.sequence === this.animationAck.sequence) {
      const a=this.animationAck;
      if (event.status === WEB2_STATUS.REJECTED) {
        clearTimeout(a.timer); this.animationAck=null; a.reject(new Error(`rejected:${event.reason}`));
        this.onEvent(event); return;
      }
      if (event.status === a.status && (a.index === null || event.index === a.index)) {
        clearTimeout(a.timer); this.animationAck=null; a.resolve(event); this.onEvent(event); return;
      }
    }
    if (event.status === WEB2_STATUS.RECEIVED) {
      if (!p.received) { p.received = true; clearTimeout(p.timer); p.resolve(event); }
      this.onEvent(event); return;
    }
    if (event.status === WEB2_STATUS.PUBLISHED && !p.received) return;
    if (event.status === WEB2_STATUS.REJECTED || event.status === WEB2_STATUS.PUBLISHED) {
      this.onEvent(event);
      clearTimeout(p.timer); this.pending.delete(event.sequence);
      if (!p.received) p.reject(new Error(`rejected:${event.reason}`));
    }
  }
  consumeText(text) {
    this.rxBuffered += text; let i;
    while ((i = this.rxBuffered.indexOf("\n")) >= 0) {
      this.handleLine(this.rxBuffered.slice(0, i + 1));
      this.rxBuffered = this.rxBuffered.slice(i + 1);
    }
  }
  async readLoop() {
    const decoder = new TextDecoder();
    try {
      while (this.port) {
        this.reader = this.port.readable.getReader();
		try { for (;;) { const { value, done } = await this.reader.read(); if (done) throw new Error("serial_read_done"); this.consumeText(decoder.decode(value, { stream:true })); } }
		finally { this.reader.releaseLock(); this.reader = null; }
	  }
	} catch (error) { if (this.port) { this.emit(WEB2_STATUS.READ_ERROR, { error:String(error) }, true); await this.disconnect(); } }
  }
  diagnosticTrace() { return this.trace.join("\n") + (this.trace.length ? "\n" : ""); }
  clearTrace() { this.trace.length = 0; }
}
