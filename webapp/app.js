import { WIDTH, HEIGHT, EXAMPLES, EXAMPLE_LABELS, cellIsSet, setCell, toDocument, parseDocument, exportC } from "./bitmap-core.js?v=0.40";
import { UPPERCASE,LOWERCASE,HIRAGANA,KATAKANA,NUMBERS,SYMBOLS,rasterizeGlyph } from "./glyph-core.js?v=0.40";
import { Web2Serial, WEB2_STATUS } from "./web2-serial.js";
import { serialMessage } from "./ui-core.js";

const grid = document.querySelector("#grid");
const status = document.querySelector("#status");
const nameInput = document.querySelector("#frame-name");
const cells = [];
let columns = [...EXAMPLES.G14];
let undo = [];
let redo = [];
let painting = false;
let paintValue = true;
let serialClient = null;
let animationFrames = [[...EXAMPLES.G14]], selectedAnimation = 0, previewTimer = null;
const monitor = {
  connection:document.querySelector("#monitor-connection"), transfer:document.querySelector("#monitor-transfer"),
  sync:document.querySelector("#monitor-sync"), active:document.querySelector("#monitor-active"),
  diag:document.querySelector("#monitor-diag"), error:document.querySelector("#monitor-error"),
  log:document.querySelector("#monitor-log"), auto:document.querySelector("#monitor-autoscroll")
};
const visibleLog = [];
function appendMonitor(record) {
  visibleLog.push(record); if (visibleLog.length > 500) visibleLog.splice(0, visibleLog.length - 500);
  monitor.log.textContent = visibleLog.join("\n") + "\n";
  if (monitor.auto.checked) monitor.log.scrollTop = monitor.log.scrollHeight;
}

for (let y = 0; y < HEIGHT; y++) for (let x = 0; x < WIDTH; x++) {
  const button = document.createElement("button");
  button.type = "button";
  button.className = "cell";
  button.dataset.x = x;
  button.dataset.y = y;
  button.setAttribute("aria-label", `列 ${x + 1}、行 ${y + 1}`);
  grid.append(button);
  cells.push(button);
}

function render(message = "編集できます。") {
  cells.forEach(cell => {
    const on = cellIsSet(columns, Number(cell.dataset.x), Number(cell.dataset.y));
    cell.classList.toggle("on", on);
    cell.setAttribute("aria-pressed", String(on));
  });
  document.querySelector("#undo").disabled = undo.length === 0;
  document.querySelector("#redo").disabled = redo.length === 0;
  status.textContent = message;
}
function replace(next, message) {
  if (next.every((v, i) => v === columns[i])) { render(message); return; }
  undo.push(columns); if (undo.length > 100) undo.shift();
  columns = [...next]; redo = []; animationFrames[selectedAnimation]=[...columns];
  render(message); renderAnimation();
}
function paint(cell) {
  const x = Number(cell.dataset.x), y = Number(cell.dataset.y);
  const next = setCell(columns, x, y, paintValue);
  replace(next, paintValue ? "描画しました。" : "消去しました。");
}
grid.addEventListener("pointerdown", event => {
  const cell = event.target.closest(".cell"); if (!cell) return;
  event.preventDefault(); painting = true;
  paintValue = !cell.classList.contains("on");
  grid.setPointerCapture(event.pointerId); paint(cell);
});
grid.addEventListener("pointermove", event => {
  if (!painting) return;
  const hit = document.elementFromPoint(event.clientX, event.clientY)?.closest(".cell");
  if (hit && grid.contains(hit)) paint(hit);
});
grid.addEventListener("pointerup", () => { painting = false; });
grid.addEventListener("pointercancel", () => { painting = false; });
grid.addEventListener("click", event => {
  if (event.detail !== 0) return; // Keyboard activation; pointer drawing is handled above.
  const cell = event.target.closest(".cell"); if (!cell) return;
  paintValue = !cell.classList.contains("on"); paint(cell);
});

document.querySelector("#clear").onclick = () => replace(Array(WIDTH).fill(0), "クリアしました。");
document.querySelector("#fill").onclick = () => replace(Array(WIDTH).fill(0x1fff), "すべて点灯にしました。");
document.querySelector("#undo").onclick = () => { if (undo.length) { redo.push(columns); columns = undo.pop(); animationFrames[selectedAnimation]=[...columns]; render("元に戻しました。"); renderAnimation(); } };
document.querySelector("#redo").onclick = () => { if (redo.length) { undo.push(columns); columns = redo.pop(); animationFrames[selectedAnimation]=[...columns]; render("やり直しました。"); renderAnimation(); } };
const exampleSelect=document.querySelector("#example");
for(const [id,label] of Object.entries(EXAMPLE_LABELS)){const o=document.createElement("option");o.value=id;o.textContent=label;exampleSelect.append(o);} exampleSelect.value="G14";
exampleSelect.onchange = event => { const value = event.target.value; if (EXAMPLES[value]) { nameInput.value = EXAMPLE_LABELS[value]; replace(EXAMPLES[value], `${EXAMPLE_LABELS[value]} を読み込みました。`); } else render("未知のギャラリーIDです。ページを再読み込みしてください。"); };
const alpha=document.querySelector("#glyph-alpha");for(const [label,values] of [["大文字 A–Z",UPPERCASE],["小文字 a–z",LOWERCASE]]){const group=document.createElement("optgroup");group.label=label;for(const value of values){const o=document.createElement("option");o.value=value;o.textContent=value;group.append(o);}alpha.append(group);}
for(const [id,values] of [["glyph-alpha",[]],["glyph-hiragana",HIRAGANA],["glyph-katakana",KATAKANA],["glyph-number",NUMBERS],["glyph-symbol",SYMBOLS]]){const s=document.querySelector(`#${id}`);for(const value of values){const o=document.createElement("option");o.value=value;o.textContent=value;s.append(o);}s.onchange=()=>{if(!s.value)return;try{nameInput.value=s.value;replace(rasterizeGlyph(s.value),`${s.value} を点描にしました。`);}catch(e){render(`文字を描けません (${e.message})`);}s.value="";};}
document.querySelector("#export-json").onclick = () => download(`${safeName()}.json`, JSON.stringify(toDocument(columns, nameInput.value.trim() || "UNTITLED"), null, 2), "application/json");
document.querySelector("#export-c").onclick = () => download(`${safeName()}.h`, exportC(columns) + "\n", "text/plain");
document.querySelector("#import-json").onclick = () => document.querySelector("#file").click();
document.querySelector("#file").onchange = async event => {
  const file = event.target.files[0]; if (!file) return;
  try {
    const doc = parseDocument(await file.text());
    nameInput.value = doc.frames[0].name; replace(doc.frames[0].columns, `読込成功。${doc.frames.length > 1 ? "WEB1 では先頭フレームを編集します。" : ""}`);
  } catch (error) { status.textContent = `読込拒否: ${error.message}`; }
  event.target.value = "";
};
const connectButton = document.querySelector("#serial-connect");
const disconnectButton = document.querySelector("#serial-disconnect");
const sendButton = document.querySelector("#serial-send");
const animationSend = document.querySelector("#anim-send");
const connectionState = document.querySelector("#connection-state");
function renderAnimation() {
  const list=document.querySelector("#anim-list"); list.replaceChildren();
  animationFrames.forEach((frame,i)=>{const li=document.createElement("li"),button=document.createElement("button");button.textContent=`フレーム ${i+1}`;button.setAttribute("aria-current",String(i===selectedAnimation));button.onclick=()=>{selectedAnimation=i;columns=[...frame];undo=[];redo=[];render(`アニメーション ${i+1} を編集中`);renderAnimation();};li.append(button);list.append(li);});
  drawAnimationPreview(selectedAnimation);
}
function drawAnimationPreview(index) {
  const preview=document.querySelector("#anim-preview"), frame=animationFrames[index];
  preview.replaceChildren(); preview.dataset.frame=String(index);
  preview.setAttribute("aria-label",`プレビュー フレーム ${index+1}/${animationFrames.length}`);
  for(let y=0;y<HEIGHT;y++)for(let x=0;x<WIDTH;x++){const pixel=document.createElement("span");pixel.className=`preview-pixel${cellIsSet(frame,x,y)?" on":""}`;preview.append(pixel);}
}
document.querySelector("#anim-add").onclick=()=>{if(animationFrames.length>=4){status.textContent="最大4フレームです。";return;}animationFrames[selectedAnimation]=[...columns];animationFrames.push([...columns]);selectedAnimation=animationFrames.length-1;undo=[];redo=[];renderAnimation();};
document.querySelector("#anim-remove").onclick=()=>{if(animationFrames.length<=1){status.textContent="最低1フレーム必要です。";return;}animationFrames.splice(selectedAnimation,1);selectedAnimation=Math.min(selectedAnimation,animationFrames.length-1);columns=[...animationFrames[selectedAnimation]];undo=[];redo=[];render("フレームを削除しました。");renderAnimation();};
function moveAnimation(delta){const to=selectedAnimation+delta;if(to<0||to>=animationFrames.length)return;[animationFrames[selectedAnimation],animationFrames[to]]=[animationFrames[to],animationFrames[selectedAnimation]];selectedAnimation=to;renderAnimation();}
document.querySelector("#anim-up").onclick=()=>moveAnimation(-1);document.querySelector("#anim-down").onclick=()=>moveAnimation(1);
document.querySelector("#anim-demo").onclick=()=>{animationFrames=[[...EXAMPLES.G14],[...EXAMPLES.G15],[...EXAMPLES.G16],[...EXAMPLES.G17]];selectedAnimation=0;columns=[...animationFrames[0]];nameInput.value="顔";undo=[];redo=[];renderAnimation();render("顔の4フレームデモを読み込みました。");};
document.querySelector("#anim-play").onclick=()=>{if(previewTimer){clearInterval(previewTimer);previewTimer=null;drawAnimationPreview(selectedAnimation);status.textContent="プレビューを停止しました。";return;}let i=selectedAnimation;previewTimer=setInterval(()=>{i=(i+1)%animationFrames.length;drawAnimationPreview(i);},Math.max(120,Number(document.querySelector("#anim-hold").value)*120));status.textContent="プレビュー中です。";};
function serialEvent(event) {
  if (event.status === "RAW") {
    appendMonitor(event.record);
    const d = event.diagnostic;
    if (d?.kind === "SESSION") monitor.connection.textContent = `boot=${d.boot} uptime=${d.uptimeMs}ms recovery=${d.recovery}`;
    if (d?.kind === "RX_STATS") monitor.diag.textContent = `UART bytes=${d.bytes} errors=${d.errors} overflow=${d.overflow} checksum=${d.checksum} framing=${d.framing} uart=${d.uartErrors}`;
    if (d?.kind === "ACTIVE") monitor.active.textContent = `epoch=${d.epoch} updates=${d.updates} accepted=${d.accepted} faults=${d.faults}`;
    if (d?.kind === "SENSOR_SYNC") monitor.sync.textContent = `epoch=${d.epoch} sync=${d.sync} transition=${d.transition} quality=${d.quality}`;
    if (d?.kind === "PIPELINE") monitor.diag.textContent = `seq=${d.sequence} submitted=${d.submitted} blocked=${d.blocked}`;
    if (d?.kind === "SUBMIT") monitor.diag.textContent = `WEB2_SUBMIT seq=${d.sequence} epoch=${d.epoch} status=${d.status} reason=${d.reason}`;
    return;
  }
  const friendly = serialMessage(event.status, event);
  if (friendly) status.textContent = friendly;
  if (event.status === WEB2_STATUS.PORT_OPEN) { monitor.connection.textContent = "接続確認中"; connectionState.textContent="接続を確認中"; connectionState.className="state state-busy"; }
  if (event.status === WEB2_STATUS.DEVICE_READY) { monitor.connection.textContent = "接続済み"; connectionState.textContent="接続済み"; connectionState.className="state state-on"; }
  if (event.status === WEB2_STATUS.RECEIVED) monitor.transfer.textContent = `seq=${event.sequence} ACK RECEIVED（表示準備中）`;
  if (event.status === WEB2_STATUS.PUBLISHED) monitor.transfer.textContent = `seq=${event.sequence} ACK PUBLISHED（表示準備完了）`;
  if (event.status === WEB2_STATUS.SAVED) monitor.transfer.textContent = `seq=${event.sequence} ACK SAVED（不揮発保存完了 generation=${event.generation}）`;
  if (event.status === WEB2_STATUS.REJECTED) { monitor.transfer.textContent = `seq=${event.sequence} 拒否`; monitor.error.textContent = `NACK ${event.reason}`; }
  if (event.status === WEB2_STATUS.TIMEOUT) monitor.error.textContent = `タイムアウト（${event.phase}）`;
  if (event.status === WEB2_STATUS.TX_ATTEMPTED) monitor.transfer.textContent = `seq=${event.sequence} TX 試行中`;
  if (event.status === WEB2_STATUS.TX_COMPLETED) monitor.transfer.textContent = `seq=${event.sequence} TX 書き込み完了・ACK 待ち`;
  if (event.status === WEB2_STATUS.WRITE_FAILED) monitor.error.textContent = `送信エラー: ${event.error}`;
  if (event.status === WEB2_STATUS.READ_ERROR) monitor.error.textContent = `通信エラー: ${event.error}`;
  if (event.status === WEB2_STATUS.DISCONNECTED) { monitor.connection.textContent = "未接続"; connectionState.textContent="未接続"; connectionState.className="state state-off"; monitor.transfer.textContent += "（オフライン・表示状態は不明）"; monitor.diag.textContent += "（古い値）"; monitor.sync.textContent += "（古い値）"; monitor.active.textContent += "（古い値）"; }
  if ([WEB2_STATUS.PUBLISHED,WEB2_STATUS.REJECTED,WEB2_STATUS.TIMEOUT].includes(event.status) && serialClient?.port) {
    sendButton.disabled=false; animationSend.disabled=false;
  }
}
connectButton.onclick = async () => {
  try {
    serialClient = new Web2Serial(navigator.serial, serialEvent); await serialClient.connect();
    connectButton.disabled = true; disconnectButton.disabled = false; sendButton.disabled = false;
    animationSend.disabled = false;
  } catch (error) { status.textContent = `接続失敗: ${error.message}`; }
};
disconnectButton.onclick = async () => {
  await serialClient?.disconnect(); connectButton.disabled = false; disconnectButton.disabled = true; sendButton.disabled = true;
  animationSend.disabled = true;
};
sendButton.onclick = async () => {
  sendButton.disabled=true; animationSend.disabled=true;
  try { await serialClient.send(columns); }
  catch (error) { sendButton.disabled=false; animationSend.disabled=false; if (!String(error.message).startsWith("rejected:")) status.textContent = `送信失敗: ${error.message}`; }
};
animationSend.onclick=async()=>{animationSend.disabled=true;sendButton.disabled=true;try{animationFrames[selectedAnimation]=[...columns];await serialClient.sendAnimation(animationFrames,Number(document.querySelector("#anim-hold").value));}catch(error){animationSend.disabled=false;sendButton.disabled=false;status.textContent=`アニメーション送信失敗: ${error.message}`;}};
document.querySelector("#monitor-download").onclick = () => download("web2_serial_trace.txt", serialClient?.diagnosticTrace() || "", "text/plain");
document.querySelector("#monitor-clear").onclick = () => { visibleLog.length = 0; monitor.log.textContent = ""; serialClient?.clearTrace(); };
function safeName() { return (nameInput.value.trim() || "bitmap").replace(/[^A-Za-z0-9_-]+/g, "_"); }
function download(name, content, type) {
  const link = document.createElement("a"); link.download = name;
  link.href = URL.createObjectURL(new Blob([content], { type })); link.click();
  setTimeout(() => URL.revokeObjectURL(link.href), 0); status.textContent = `${name} を保存しました。`;
}
render("顔 を読み込みました。");
renderAnimation();
