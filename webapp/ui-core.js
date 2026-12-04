import { EXAMPLES, setCell } from "./bitmap-core.js";

export function createEditorState() {
  return { mode:"simple", columns:[...EXAMPLES.G14], frames:[[...EXAMPLES.G14]], selected:0 };
}
export function selectSample(state, name) {
  if (!EXAMPLES[name]) throw new Error("unknown_sample");
  const columns=[...EXAMPLES[name]], frames=state.frames.map(frame=>[...frame]);
  frames[state.selected]=columns;
  return { ...state, columns, frames };
}
export function editCell(state, x, y, on) {
  const columns=setCell(state.columns,x,y,on), frames=state.frames.map(frame=>[...frame]);
  frames[state.selected]=columns;
  return { ...state, columns, frames };
}
export function switchMode(state, mode) {
  if (!["simple","advanced"].includes(mode)) throw new Error("unknown_mode");
  return { ...state, mode, columns:[...state.columns], frames:state.frames.map(frame=>[...frame]) };
}
export function serialMessage(status, detail={}) {
  const messages={DISCONNECTED:"未接続です。まず micro:bit を接続してください。",PORT_OPEN:"接続を確認しています…",DEVICE_READY:"接続できました。絵を送れます。",TX_ATTEMPTED:"送信中です…",TX_COMPLETED:"送信しました。受信確認を待っています…",RECEIVED:"受信されました。まだ表示準備中です。micro:bit を振ってください。",PUBLISHED:"表示準備ができました。保存完了までは電源を切らないでください。",SAVED:"保存完了。電源を切り、モバイルバッテリーへつなぎ直せます。起動後はRESETを1回押してから振ってください。",BUSY:"前の表示がまだ待機中かもしれません。もう一度振ってから、再送してください。",TIMEOUT:"応答がありません。接続を確認して、必要ならもう一度送ってください。",WRITE_FAILED:"送信できませんでした。USB 接続を確認してください。",READ_ERROR:"通信が切れました。接続し直してください。"};
  if(status==="REJECTED")return detail.reason==="BUSY"?messages.BUSY:`micro:bit が受け付けませんでした（${detail.reason||"不明"}）。内容と接続を確認してください。`;
  return messages[status]||"";
}
