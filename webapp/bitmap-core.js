export const WIDTH = 16;
export const HEIGHT = 13;
export const VALID_MASK = 0x1fff;
export const FORMAT = "microbit-vres13-bitmap";
export const VERSION = 1;
export const ORIENTATION = "columns-left-to-right;bit0-top-row";

export const EXAMPLES = Object.freeze({
  FRAME: [0x1fff, 0x1001, 0x1001, 0x1001, 0x1001, 0x1001, 0x1001, 0x1001,
    0x1001, 0x1001, 0x1001, 0x1001, 0x1001, 0x1001, 0x1001, 0x1fff],
  ROBOT_FACE: [0x07fc,0x0ffe,0x1c07,0x1803,0x1b9b,0x1bdb,0x1adb,0x1bc3,0x1bc3,0x1adb,0x1bdb,0x1b9b,0x1803,0x1c07,0x0ffe,0x07fc],
  HALLOWEEN_PUMPKIN:[448,1008,2040,3308,3532,6652,6654,7359,7357,6652,6652,3532,3308,2040,1008,448],
  CHRISTMAS_TREE:[512,768,896,928,3056,7156,8190,8191,8190,7156,3056,928,896,768,512,0],
  SNOWMAN:[0,1664,2304,4532,4556,4487,4503,6055,4503,4487,4556,4532,2304,1664,0,0],
  CHRISTMAS_STAR:[0,16,6192,3696,2032,2040,1020,511,1020,2040,2032,3696,6192,16,0,0],
  G01:[448,1008,2040,3308,3532,6652,6654,7359,7357,6652,6652,3532,3308,2040,1008,448],
  G02:[496,1016,2044,1916,3790,3278,3582,3582,3582,3582,3278,3790,1916,2044,1016,496],
  G03:[0,16,6192,3696,2032,2040,1020,511,1020,2040,2032,3696,6192,16,0,0],
  G04:[0,16,6192,3664,2448,1048,518,257,518,1048,2448,3664,6192,16,0,0],
  G05:[1984,64,1984,64,2001,10,1924,586,593,1984,0,1159,1344,1344,576,0],
  G06:[512,768,896,928,3056,7156,8190,8191,8190,7156,3056,928,896,768,512,0],
  G07:[0,1664,2304,4532,4556,4487,4503,6055,4503,4487,4556,4532,2304,1664,0,0],
  G08:[0,8120,8122,8125,8125,8125,8125,6,8125,8125,8125,8125,8122,8120,0,0],
  G09:[3072,7680,7936,7936,8064,8079,8185,8185,8185,8185,8185,8185,8185,8185,4095,0],
  G10:[1536,1920,2016,2040,2044,2046,8190,8191,8190,2046,2044,2040,2016,1920,1536,0],
  G11:[0,0,2048,6144,6144,8160,8166,8175,8166,8160,6144,6144,2048,0,0,0],
  G12:[0,0,4224,8128,8160,8176,5114,4607,5114,8176,8160,8128,4224,0,0,0],
  G13:[0,64,64,224,224,496,2044,8191,2044,496,224,224,64,64,0,0],
  G14:[8191,4097,4097,4097,4153,4665,4609,4609,4609,4609,4665,4153,4097,4097,4097,8191],
  G15:[8191,4097,4097,4353,4665,5177,5121,5121,5121,5121,5177,4665,4353,4097,4097,8191],
  G16:[8191,4097,4097,4369,4873,5385,5393,5377,5377,5393,5385,4873,4369,4097,4097,8191],
  G17:[8191,4097,4097,4641,4377,4249,4225,4225,4225,4225,4249,4377,4641,4097,4097,8191],
  HEART: [0x0000,0x0018,0x003c,0x007e,0x00fe,0x01fe,0x03fc,0x07f8,0x07f8,0x03fc,0x01fe,0x00fe,0x007e,0x003c,0x0018,0x0000]
});

export const EXAMPLE_LABELS = Object.freeze({
  FRAME:"わく",G01:"ハロウィンのかぼちゃ",G02:"ハロウィンのかぼちゃ2",G03:"星",G04:"星(白抜き)",G05:"X' mas",G06:"クリスマスツリー",G07:"雪だるま",G08:"プレゼント",G09:"サンタブーツ",G10:"ベル",G11:"キャンドル",G12:"教会",G13:"ダイヤ",G14:"顔",G15:"顔(スマイル)",G16:"顔(ビッグスマイル)",G17:"顔(泣き)",HEART:"ハート"
});

export function validateColumns(columns) {
  if (!Array.isArray(columns) || columns.length !== WIDTH) {
    throw new Error(`columns は ${WIDTH} 要素の配列である必要があります。`);
  }
  return columns.map((value, index) => {
    if (!Number.isInteger(value) || value < 0 || value > VALID_MASK) {
      throw new Error(`columns[${index}] は 0..0x1fff の整数である必要があります。`);
    }
    return value;
  });
}

export function toDocument(columns, name = "UNTITLED") {
  return {
    format: FORMAT,
    version: VERSION,
    width: WIDTH,
    height: HEIGHT,
    orientation: ORIENTATION,
    frames: [{ name, columns: validateColumns(columns) }]
  };
}

export function parseDocument(input) {
  let doc;
  try { doc = typeof input === "string" ? JSON.parse(input) : input; }
  catch { throw new Error("JSON を解析できません。"); }
  if (!doc || typeof doc !== "object" || Array.isArray(doc)) throw new Error("JSON のルートはオブジェクトである必要があります。");
  if (doc.format !== FORMAT || doc.version !== VERSION) throw new Error("未対応の format または version です。");
  if (doc.width !== WIDTH || doc.height !== HEIGHT || doc.orientation !== ORIENTATION) throw new Error("寸法または orientation が正規形式と一致しません。");
  if (!Array.isArray(doc.frames) || doc.frames.length < 1) throw new Error("frames には1個以上のフレームが必要です。");
  const frames = doc.frames.map((frame, index) => {
    if (!frame || typeof frame !== "object" || Array.isArray(frame)) throw new Error(`frames[${index}] が不正です。`);
    if (typeof frame.name !== "string" || frame.name.length < 1 || frame.name.length > 64) throw new Error(`frames[${index}].name が不正です。`);
    return { name: frame.name, columns: validateColumns(frame.columns) };
  });
  return { format: FORMAT, version: VERSION, width: WIDTH, height: HEIGHT, orientation: ORIENTATION, frames };
}

export function cellIsSet(columns, x, y) { return (columns[x] & (1 << y)) !== 0; }
export function setCell(columns, x, y, on) {
  const copy = validateColumns(columns);
  copy[x] = on ? copy[x] | (1 << y) : copy[x] & ~(1 << y);
  return copy;
}
export function exportC(columns) {
  const values = validateColumns(columns).map(value => `0x${value.toString(16).padStart(4, "0")}U`);
  return `static const uint16_t bitmap[16] = {\n\t${values.slice(0, 8).join(", ")},\n\t${values.slice(8).join(", ")}\n};`;
}
