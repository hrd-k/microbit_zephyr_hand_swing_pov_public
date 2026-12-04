import { GLYPH_BITMAPS } from "./glyph-data.js?v=0.40";
export const UPPERCASE=Array.from("ABCDEFGHIJKLMNOPQRSTUVWXYZ");
export const LOWERCASE=Array.from("abcdefghijklmnopqrstuvwxyz");
export const ALPHABET=[...UPPERCASE,...LOWERCASE];
export const HIRAGANA=Array.from("あいうえおかきくけこさしすせそたちつてとなにぬねのはひふへほまみむめもやゆよらりるれろわをんがぎぐげござじずぜぞだぢづでどばびぶべぼぱぴぷぺぽ");
export const KATAKANA=Array.from("アイウエオカキクケコサシスセソタチツテトナニヌネノハヒフヘホマミムメモヤユヨラリルレロワヲンガギグゲゴザジズゼゾダヂヅデドバビブベボパピプペポ");
export const NUMBERS=Array.from({length:100},(_,i)=>String(i));
export const SYMBOLS=["#","!","?"];
const entries=[...UPPERCASE.map((c,i)=>[c,GLYPH_BITMAPS.uppercase[i]]),...LOWERCASE.map((c,i)=>[c,GLYPH_BITMAPS.lowercase[i]]),...HIRAGANA.map((c,i)=>[c,GLYPH_BITMAPS.hiragana[i]]),...KATAKANA.map((c,i)=>[c,GLYPH_BITMAPS.katakana[i]]),...NUMBERS.map((c,i)=>[c,GLYPH_BITMAPS.numbers[i]]),...SYMBOLS.map((c,i)=>[c,GLYPH_BITMAPS.symbols[i]])];
export const GLYPH_COUNT=entries.length;
const glyphs=new Map(entries);
export function rasterizeGlyph(text){const bitmap=glyphs.get(text);if(!bitmap)throw new Error("glyph_not_selectable");return [...bitmap];}
