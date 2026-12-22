// Run with Node and lv_font_conv 1.5.3.
// Flash keeps the Medium/Bold UI fonts and a small regular fallback; the full
// Chinese font is written to assets/fonts/qiye_cn.qfont for the TF card/PSRAM.
const path = require('node:path');
const fs = require('node:fs');
const zlib = require('node:zlib');
process.chdir(__dirname);
const base = path.resolve('.debug-tools/font-tools/node_modules/lv_font_conv');
const ft = require(base + '/lib/freetype');
const render = ft.glyph_render;
let weight;
ft.glyph_render = (...args) => {
  const glyph = render(...args);
  // Extend strokes by a fraction of a pixel without changing character advances.
  glyph.pixels = glyph.pixels.map((row,y) => row.map((v,x) => {
    const near = Math.max(row[x-1] || 0, glyph.pixels[y-1]?.[x] || 0);
    return Math.round(v + Math.max(0,near-v)*weight);
  }));
  return glyph;
};
const cli = require(base + '/lib/cli');
const collectFontData = require(base + '/lib/collect_font_data');
const LvFont = require(base + '/lib/writers/lvgl/lv_font');
const buildCmaps = require(base + '/lib/font/cmap_build_subtables');

async function build(name, size, symbols, bold, face = 'Regular', bpp = 4) {
  weight = bold;
  const file = 'QiyeHome/' + name + '.c';
  await cli.run(['--font', '.debug-tools/NotoSansCJKsc-' + face + '.otf', '--size', '' + size,
    '--bpp', String(bpp), '--format', 'lvgl', '--lv-include', 'lvgl.h', '--no-compress', '--no-kerning',
    '--symbols', symbols, '-o', file]);
  if (name !== 'qiye_watch') {
    const fallback = 'qiye_fallback_' + size;
    const data = fs.readFileSync(file, 'utf8')
      .replace('/*Initialize a public', 'LV_FONT_DECLARE(' + fallback + ');\n/*Initialize a public')
      .replace('.fallback = NULL,', '.fallback = &' + fallback + ',');
    fs.writeFileSync(file, data);
  }
}

function align4(buffer) {
  const pad = (4 - (buffer.length % 4)) % 4;
  return pad ? Buffer.concat([buffer, Buffer.alloc(pad)]) : buffer;
}

function readDisplaySource() {
  const folder = 'QiyeHome';
  return fs.readdirSync(folder).filter(name => /\.(h|cpp|ino)$/.test(name))
    .map(name => fs.readFileSync(path.join(folder, name), 'utf8')).join('');
}

function gb2312Symbols() {
  const decoder = new TextDecoder('gbk');
  const chars = [];
  for (let high = 0xb0; high <= 0xf7; high++) {
    for (let low = 0xa1; low <= 0xfe; low++) {
      try {
        const ch = decoder.decode(Uint8Array.from([high, low]));
        if (/^[\u4e00-\u9fff]$/.test(ch)) chars.push(ch);
      } catch (_) { /* skip invalid pairs */ }
    }
  }
  return chars;
}

async function buildFallbackFont(symbols) {
  weight = 0;
  const file = 'QiyeHome/qiye_cn.c';
  await cli.run(['--font', '.debug-tools/NotoSansCJKsc-Regular.otf', '--size', '18',
    '--bpp', '2', '--format', 'lvgl', '--lv-include', 'lvgl.h', '--no-compress',
    '--symbols', symbols, '-o', file]);
}

async function buildExternalFont(symbols, output) {
  weight = 0;
  // Match the 3.5B assistant's qiye_label for characters outside its UI subset.
  const fontPath = path.resolve('.debug-tools/NotoSansCJKsc-Bold.otf');
  const options = {
    size: 20, bpp: 2, no_compress: true, no_kerning: true, lcd: false, lcd_v: false,
    use_color_info: false, fast_kerning: false, output, lv_font_name: 'qiye_cn',
    font: [{ source_path: fontPath, source_bin: fs.readFileSync(fontPath), ranges: [{ symbols }] }],
  };
  const fontData = await collectFontData(options);
  const lv = new LvFont(fontData, options);
  lv.glyf.lv_compile();

  const glyphCount = fontData.glyphs.length + 1;
  const glyphRecords = Buffer.alloc(glyphCount * 12);
  const bitmapParts = [];
  let bitmapLength = 0;
  for (let id = 1; id < glyphCount; id++) {
    const entry = lv.glyf.lv_data[id];
    if (!entry) throw new Error('missing glyph id ' + id);
    if (entry.offset !== bitmapLength) throw new Error('bitmap offset mismatch at ' + id);
    bitmapParts.push(entry.bin);
    bitmapLength += entry.bin.length;
    const bbox = entry.glyph.bbox;
    const adv = Math.round(entry.glyph.advanceWidth * 16);
    if (entry.offset >= (1 << 20) || adv > 0xfff || bbox.width > 255 || bbox.height > 255 ||
        bbox.x < -128 || bbox.x > 127 || bbox.y < -128 || bbox.y > 127) {
      throw new Error('glyph metrics exceed compact font limits at ' + id);
    }
    const at = id * 12;
    glyphRecords.writeUInt32LE(entry.offset, at);
    glyphRecords.writeUInt16LE(adv, at + 4);
    glyphRecords.writeUInt8(bbox.width, at + 6);
    glyphRecords.writeUInt8(bbox.height, at + 7);
    glyphRecords.writeInt8(bbox.x, at + 8);
    glyphRecords.writeInt8(bbox.y, at + 9);
  }
  const bitmap = Buffer.concat(bitmapParts);

  const plans = buildCmaps(fontData.glyphs.map(g => g.code));
  const cmaps = [];
  for (const [format, codes] of plans) {
    const min = codes[0];
    const max = codes[codes.length - 1];
    const start = lv.glyph_id[codes[0]];
    const item = { rangeStart: min, rangeLength: max - min + 1, glyphStart: start, listLength: 0,
      type: 0, unicode: null, glyphOfs: null };
    if (format === 'format0_tiny') {
      item.type = 2;
    } else if (format === 'format0') {
      item.type = 0;
      item.listLength = item.rangeLength;
      const ids = Buffer.alloc(item.rangeLength);
      for (let code = min; code <= max; code++) {
        const gid = lv.glyph_id[code];
        if (gid === undefined) continue;
        const delta = gid - start;
        if (delta < 0 || delta > 255) throw new Error('cmap format0 delta out of range');
        ids[code - min] = delta;
      }
      item.glyphOfs = ids;
    } else if (format === 'sparse_tiny' || format === 'sparse') {
      item.type = format === 'sparse_tiny' ? 3 : 1;
      item.listLength = codes.length;
      const unicodes = Buffer.alloc(codes.length * 2);
      codes.forEach((code, index) => unicodes.writeUInt16LE(code - min, index * 2));
      item.unicode = unicodes;
      if (format === 'sparse') {
        const ids = Buffer.alloc(codes.length * 2);
        codes.forEach((code, index) => {
          const delta = lv.glyph_id[code] - start;
          if (delta < 0 || delta > 65535) throw new Error('cmap sparse delta out of range');
          ids.writeUInt16LE(delta, index * 2);
        });
        item.glyphOfs = ids;
      }
    } else {
      throw new Error('unexpected cmap format ' + format);
    }
    cmaps.push(item);
  }
  if (cmaps.length > 64 || glyphCount > 12000 || bitmap.length > (1 << 20))
    throw new Error('external font exceeds QiyeFont.cpp limits');

  let kernPairs = [];
  let kernScale = 0;
  if (lv.hasKerning()) {
    if (lv.kern.should_use_format3()) throw new Error('font kerning requires format3');
    kernPairs = lv.kern.collect_format0_data();
    kernScale = Math.round(lv.kerningScale * 16);
  }
  const kernIds = Buffer.alloc(kernPairs.length * 4);
  const kernValues = Buffer.alloc(kernPairs.length);
  kernPairs.forEach((pair, index) => {
    kernIds.writeUInt16LE(pair[0], index * 4);
    kernIds.writeUInt16LE(pair[1], index * 4 + 2);
    const value = lv.kernToFP(pair[2]);
    if (value < -128 || value > 127) throw new Error('kerning value out of range');
    kernValues.writeInt8(value, index);
  });

  const headerSize = 96;
  const cmapMetaSize = 20;
  let cursor = headerSize;
  const bitmapOffset = cursor; cursor = Math.ceil((cursor + bitmap.length) / 4) * 4;
  const glyphsOffset = cursor; cursor = Math.ceil((cursor + glyphRecords.length) / 4) * 4;
  const cmapMetaOffset = cursor; cursor += cmaps.length * cmapMetaSize;
  cursor = Math.ceil(cursor / 4) * 4;
  const cmapDataOffset = cursor;
  for (const item of cmaps) {
    if (item.unicode) {
      item.unicodeOffset = cursor;
      cursor = Math.ceil((cursor + item.unicode.length) / 4) * 4;
    } else item.unicodeOffset = 0xffffffff;
    if (item.glyphOfs) {
      item.glyphOfsOffset = cursor;
      cursor = Math.ceil((cursor + item.glyphOfs.length) / 4) * 4;
    } else item.glyphOfsOffset = 0xffffffff;
  }
  const kernIdsOffset = cursor; cursor = Math.ceil((cursor + kernIds.length) / 4) * 4;
  const kernValuesOffset = cursor; cursor += kernValues.length;
  const totalSize = Math.ceil(cursor / 4) * 4;
  const out = Buffer.alloc(totalSize);
  bitmap.copy(out, bitmapOffset);
  glyphRecords.copy(out, glyphsOffset);
  cmaps.forEach((item, index) => {
    const at = cmapMetaOffset + index * cmapMetaSize;
    out.writeUInt32LE(item.rangeStart, at);
    out.writeUInt16LE(item.rangeLength, at + 4);
    out.writeUInt16LE(item.glyphStart, at + 6);
    out.writeUInt16LE(item.listLength, at + 8);
    out.writeUInt8(item.type, at + 10);
    out.writeUInt32LE(item.unicodeOffset, at + 12);
    out.writeUInt32LE(item.glyphOfsOffset, at + 16);
    if (item.unicode) item.unicode.copy(out, item.unicodeOffset);
    if (item.glyphOfs) item.glyphOfs.copy(out, item.glyphOfsOffset);
  });
  kernIds.copy(out, kernIdsOffset);
  kernValues.copy(out, kernValuesOffset);

  out.write('QYF1', 0, 'ascii');
  out.writeUInt16LE(1, 4);
  out.writeUInt16LE(headerSize, 6);
  out.writeUInt32LE(totalSize, 8);
  out.writeUInt32LE(zlib.crc32(out.subarray(headerSize)) >>> 0, 12);
  out.writeUInt16LE(fontData.ascent - fontData.descent, 16);
  out.writeUInt16LE(-fontData.descent, 18);
  out[20] = 2;
  out[21] = cmaps.length;
  out[22] = 0;
  out[23] = 0;
  out.writeUInt32LE(glyphCount, 24);
  out.writeUInt32LE(bitmap.length, 28);
  out.writeUInt32LE(kernScale >>> 0, 32);
  out.writeUInt32LE(kernPairs.length, 36);
  out.writeInt16LE(fontData.underlinePosition, 40);
  out.writeUInt16LE(fontData.underlineThickness, 42);
  out.writeUInt32LE(bitmapOffset, 44);
  out.writeUInt32LE(glyphsOffset, 48);
  out.writeUInt32LE(cmapMetaOffset, 52);
  out.writeUInt32LE(cmapDataOffset, 56);
  out.writeUInt32LE(kernIdsOffset, 60);
  out.writeUInt32LE(kernValuesOffset, 64);
  fs.mkdirSync(path.dirname(output), { recursive: true });
  fs.writeFileSync(output, out);
  console.log(`External Chinese font: ${glyphCount - 1} glyphs, ${totalSize} bytes -> ${output}`);
}

async function buildTfFont(headerChars) {
  const extra = '°·、，。？！…：；“”‘’（）【】《》〈〉「」『』〔〕—–－～﹏／％＋＝＆＃＠＊￥' +
    '℃℉±×÷≈≠≤≥∞√πΩμΔαβγ→←↑↓↔⇒•‧▪●○◆◇★☆※①②③④⑤⑥⑦⑧⑨⑩' +
    '０１２３４５６７８９囧喵哒噢嗯嗨嘿哇咱啥咯咋啰唠萌蛙栖页奶蛙桌搭氛围感松弛疗愈';
  const fullChars = [...new Set([...gb2312Symbols(), ...headerChars, ...extra])].sort().join('');
  const externalSymbols = Array.from({ length: 95 }, (_, i) => String.fromCharCode(i + 32)).join('') + fullChars;
  await buildExternalFont(externalSymbols, 'assets/fonts/qiye_cn.qfont');
}

(async () => {
  const sourceChars = [...new Set(readDisplaySource().match(/[^\x00-\x7f\ufeff]/gu) || [])];
  if (process.argv.includes('--tf-only')) return buildTfFont(sourceChars);
  // Noto CJK Sans OTF/SimplifiedChinese, SIL OFL (assets/NotoSans-LICENSE.txt).
  // Every text style uses the same UI alphabet, including status messages
  // defined outside the view headers. The clock has its own numeric face.
  const symbols = Array.from({ length: 95 }, (_, i) => String.fromCharCode(i + 32)).join('') +
    [...new Set([...sourceChars, ...'跑步栖页整理设计草图提交实验报告准备课堂展示发布开场介绍复习练习讲稿投屏彩排核对'])].sort().join('');
  await build('qiye_label', 20, symbols, 0, 'Bold');
  await build('qiye_ui', 18, symbols, 0, 'Medium');
  await build('qiye_caption', 16, symbols, 0, 'Regular', 2);
  await build('qiye_meta', 14, symbols, 0, 'Regular', 2);
  await build('qiye_heading', 22, symbols, 0, 'Regular', 2);
  if (process.argv.includes('--ui-only')) return;
  await build('qiye_watch', 58, '0123456789:-', 1);

  await buildFallbackFont(symbols);

  await buildTfFont(sourceChars);
})();
