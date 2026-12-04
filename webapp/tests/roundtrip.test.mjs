import assert from "node:assert/strict";
import { EXAMPLES, FORMAT, ORIENTATION, parseDocument, toDocument, exportC, setCell } from "../bitmap-core.js";

for (const [name, columns] of Object.entries(EXAMPLES)) {
  const json = JSON.stringify(toDocument(columns, name));
  assert.deepEqual(parseDocument(json).frames[0], { name, columns });
  assert.match(exportC(columns), /static const uint16_t bitmap\[16\]/);
}
const asymmetric = [0x1003,0x0001,0x0004,0x0400,0x0808,0x0001,0x0010,0x0040,0x0202,0x0020,0x1100,0x0004,0x0080,0x0800,0x0018,0x1400];
assert.deepEqual(parseDocument(JSON.stringify(toDocument(asymmetric, "ASYM_SPARSE"))).frames[0].columns, asymmetric);
assert.equal(setCell(Array(16).fill(0), 3, 12, true)[3], 0x1000);
const multi = toDocument(EXAMPLES.FRAME, "FRAME"); multi.frames.push({ name:"ROBOT_FACE", columns:EXAMPLES.ROBOT_FACE });
assert.equal(parseDocument(multi).frames.length, 2);
for (const invalid of [
  {}, { format:FORMAT, version:2, width:16, height:13, orientation:ORIENTATION, frames:[] },
  { ...toDocument(EXAMPLES.FRAME), width:15 },
  { ...toDocument(EXAMPLES.FRAME), orientation:"bit0-bottom-row" },
  { ...toDocument(EXAMPLES.FRAME), frames:[{ name:"BAD", columns:[...EXAMPLES.FRAME.slice(0,15), 0x2000] }] }
]) assert.throws(() => parseDocument(invalid));
console.log("PASS: FRAME, ROBOT_FACE, ASYM_SPARSE, multiframe and invalid-input round trips");
