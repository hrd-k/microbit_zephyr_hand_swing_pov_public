import assert from "node:assert/strict";
import { EXAMPLES } from "../bitmap-core.js";
import { encodeAnimation, parseResponse, Web2Serial, WEB2_STATUS as S } from "../web2-serial.js";
import { readFile } from "node:fs/promises";
const sparse=[1,2,4,8,16,32,64,128,256,512,1024,2048,4096,0,0,1];
for(const frames of [[EXAMPLES.FRAME],[EXAMPLES.FRAME,EXAMPLES.ROBOT_FACE,sparse],[EXAMPLES.FRAME,sparse,EXAMPLES.ROBOT_FACE,sparse]]){
 const lines=encodeAnimation(9,frames,4);assert.equal(lines.length,frames.length+2);assert.ok(lines.every(x=>x.length-1<=112));assert.match(lines[0],/^@V3,9,BEGIN/);assert.match(lines.at(-1),/^@V3,9,COMMIT/);
}
assert.throws(()=>encodeAnimation(1,Array(5).fill(EXAMPLES.FRAME),4));
assert.deepEqual(parseResponse("@V3,9,ACK,RECEIVED,4,4\n"),{sequence:9,status:"RECEIVED"});
assert.deepEqual(parseResponse("@V3,9,ACK,PUBLISHED,11,0\n"),{sequence:9,status:"PUBLISHED",publication:11});
assert.deepEqual(parseResponse("@V3,9,NACK,CHECKSUM\n"),{sequence:9,status:"REJECTED",reason:"CHECKSUM"});
assert.deepEqual(parseResponse("@V3,9,ACK,BEGIN,4,4\n"),{sequence:9,status:S.BEGIN,count:4,hold:4});
assert.deepEqual(parseResponse("@V3,9,ACK,FRAME,2\n"),{sequence:9,status:S.FRAME,index:2});
assert.deepEqual(parseResponse("@V2,0,ACK,READY,WEB3_ANIM,112\n"),{sequence:0,status:"DEVICE_READY",identity:"WEB3_ANIM",lineMax:112});
const html=await readFile(new URL("../index.html",import.meta.url),"utf8"), app=await readFile(new URL("../app.js",import.meta.url),"utf8");
for(const id of ["anim-add","anim-remove","anim-up","anim-down","anim-hold","anim-play","anim-send","anim-demo"]) assert.match(html,new RegExp(`id="${id}"`));
assert.match(app,/animationFrames\[selectedAnimation\]=\[\.\.\.columns\]/);assert.match(app,/drawAnimationPreview/);assert.match(app,/preview-pixel/);assert.match(app,/EXAMPLES\.G14.*EXAMPLES\.G15.*EXAMPLES\.G16.*EXAMPLES\.G17/);

// The sender must not burst the transaction into the bounded target RX ring:
// each next record is written only after its sequence- and phase-matched ACK.
const writes=[],events=[];let client;
const writer={write:async bytes=>{const text=new TextDecoder().decode(bytes);writes.push(text);const seq=1;
  if(text.includes(",BEGIN,")) client.handleLine(`@V3,${seq},ACK,BEGIN,3,2\n`);
  else if(text.includes(",FRAME,")){const index=Number(text.split(",")[3]);client.handleLine(`@V3,${seq},ACK,FRAME,${index}\n`);}
  else client.handleLine(`@V3,${seq},ACK,RECEIVED,3,2\n`);
},releaseLock(){}};
client=new Web2Serial({},e=>events.push(e),20);client.port={};client.writer=writer;
const sent=await client.sendAnimation([EXAMPLES.FRAME,EXAMPLES.ROBOT_FACE,sparse],2);
assert.equal(sent.status,S.RECEIVED);assert.equal(writes.length,5);
assert.deepEqual(events.filter(e=>[S.BEGIN,S.FRAME,S.RECEIVED].includes(e.status)).map(e=>e.status),[S.BEGIN,S.FRAME,S.FRAME,S.FRAME,S.RECEIVED]);
await assert.rejects(client.sendAnimation([EXAMPLES.FRAME],1),/upload_busy/); // waits for PUBLISHED
client.handleLine("@V3,1,ACK,PUBLISHED,8,0\n");
const stalled=new Web2Serial({},()=>{},5);stalled.port={};stalled.writer={write:async()=>{},releaseLock(){}};
await assert.rejects(stalled.sendAnimation([EXAMPLES.FRAME],1),/animation_ack_timeout/);
console.log("WEB3_WEBAPP=PASS");
