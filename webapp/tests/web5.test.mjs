import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { EXAMPLES, EXAMPLE_LABELS, WIDTH, HEIGHT, cellIsSet, parseDocument, toDocument } from "../bitmap-core.js";
import { createEditorState, editCell, selectSample, serialMessage, switchMode } from "../ui-core.js";
import { encodeAnimation, encodeFrame } from "../web2-serial.js";

const required=["FRAME",...Array.from({length:17},(_,i)=>`G${String(i+1).padStart(2,"0")}`),"HEART"];
for(const name of required){
  assert.equal(EXAMPLES[name].length,WIDTH); assert.ok(EXAMPLES[name].every(v=>Number.isInteger(v)&&v>=0&&v<(1<<HEIGHT)));
  assert.deepEqual(parseDocument(JSON.stringify(toDocument(EXAMPLES[name],name))).frames[0].columns,EXAMPLES[name]);
  assert.ok(EXAMPLE_LABELS[name]); assert.match(encodeFrame(1,EXAMPLES[name]),/^@V2,1,16,13,[0-9a-f]{64},[0-9a-f]{8}\n$/);
}
let state=createEditorState(); state=selectSample(state,"HEART"); assert.deepEqual(state.columns,EXAMPLES.HEART);
state={...state,frames:[[...state.columns],[...EXAMPLES.SNOWMAN]],selected:0};
state=editCell(state,0,0,true); assert.equal(cellIsSet(state.frames[0],0,0),true); assert.deepEqual(state.frames[1],EXAMPLES.SNOWMAN);
const before=structuredClone(state.frames); state=switchMode(state,"advanced"); state=switchMode(state,"simple"); assert.deepEqual(state.frames,before);
for(const count of [1,4]) assert.equal(encodeAnimation(4,Array.from({length:count},(_,i)=>required.slice(2).map(n=>EXAMPLES[n])[i]),4).length,count+2);
assert.notEqual(serialMessage("RECEIVED"),serialMessage("PUBLISHED")); assert.match(serialMessage("RECEIVED"),/まだ表示準備中/); assert.match(serialMessage("PUBLISHED"),/表示準備ができました/); assert.match(serialMessage("REJECTED",{reason:"BUSY"}),/もう一度振ってから、再送/); assert.match(serialMessage("READ_ERROR"),/接続し直/);
const html=await readFile(new URL("../index.html",import.meta.url),"utf8");
for(const text of ["絵や文字を描く","つないで送る","振って表示する","アニメーション・入出力（上級者向け）","実機で見える速さは"])assert.match(html,new RegExp(text));
for(const text of ["PCに保存（JSON）","今編集中の1枚","ACK SAVED","POWER ON → RESET → SWING","はらけん工房"])assert.match(html,new RegExp(text));
assert.match(html,/href="https:\/\/note\.com\/haraken_works"[^>]*target="_blank"[^>]*rel="noopener noreferrer"/);
assert.equal((html.match(/診断トレースを保存/g)||[]).length,1);assert.doesNotMatch(html,/TX\/RX 診断を保存|id="serial-trace"/);
const appSource=await readFile(new URL("../app.js",import.meta.url),"utf8");assert.equal((appSource.match(/diagnosticTrace\(\)/g)||[]).length,1);
assert.match(appSource,/Object\.entries\(EXAMPLE_LABELS\)/);
const capacitySource=await readFile(new URL("../../tests/webapp/web5_capacity_test.c",import.meta.url),"utf8");
for(const name of required){
  const match=new RegExp(`\\{"${name}",\\{([^}]*)\\}\\}`).exec(capacitySource); assert.ok(match,`${name} capacity fixture`);
  assert.deepEqual(match[1].split(",").map(value=>Number(value.trim())),EXAMPLES[name],`${name} production fixture matches Web sample`);
}
console.log("WEB5 gallery DOM integration PASS");
