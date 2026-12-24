// What a picture or a log archive may carry, checked before it is kept.
// Pictures are public, so they lose what phones hide in them (the place, the
// phone, the time); a JPEG keeps only its turn, so it still shows upright.
// Log archives go to developers' computers, so they may hold log files and a
// board's device trees only. A device tree sent alone must read as one.
import { tr } from "./i18n.js";

const be16 = (b, o) => b[o] << 8 | b[o + 1];
const cat = parts => { const out = new Uint8Array(parts.reduce((a, p) => a + p.length, 0)); let o = 0; for (const p of parts) { out.set(p, o); o += p.length; } return out; };

// Exif's Orientation (1-8) from an APP1 body, or 0
function orientation(app1) {
  if (String.fromCharCode(...app1.slice(0, 4)) !== "Exif") return 0;
  const t = app1.subarray(6), le = t[0] === 0x49;
  const r16 = o => le ? t[o] | t[o + 1] << 8 : t[o] << 8 | t[o + 1];
  const r32 = o => le ? (t[o] | t[o + 1] << 8 | t[o + 2] << 16 | t[o + 3] << 24) >>> 0 : (t[o] << 24 | t[o + 1] << 16 | t[o + 2] << 8 | t[o + 3]) >>> 0;
  const ifd = r32(4);
  if (ifd + 2 > t.length) return 0;
  for (let i = 0, n = r16(ifd); i < n; i++) {
    const e = ifd + 2 + i * 12;
    if (e + 12 > t.length) return 0;
    if (r16(e) === 0x0112) { const v = r16(e + 8); return v >= 1 && v <= 8 ? v : 0; }
  }
  return 0;
}
// An APP1 segment that holds only the Orientation
function exifTurn(v) {
  const body = [0x45, 0x78, 0x69, 0x66, 0, 0, 0x4d, 0x4d, 0, 42, 0, 0, 0, 8, 0, 1, 0x01, 0x12, 0, 3, 0, 0, 0, 1, 0, v, 0, 0, 0, 0, 0, 0];
  return new Uint8Array([0xff, 0xe1, 0, body.length + 2, ...body]);
}
// Segments a picture needs: frames, tables, restarts, scans; JFIF, the color
// profile and Adobe's color mark. Everything else goes, and so does all after the end.
const JPEG_KEEP = m => (m >= 0xc0 && m <= 0xcf) || m === 0xdb || m === 0xdd || m === 0xdc || m === 0xe0 || m === 0xee;
export function cleanJpeg(b) {
  if (b[0] !== 0xff || b[1] !== 0xd8) return null;
  const keep = [b.subarray(0, 2)];
  let o = 2, turn = 0, scans = 0;
  while (o + 2 <= b.length) {
    if (b[o] !== 0xff) return null;
    const m = b[o + 1];
    if (m === 0xff) { o++; continue; }
    if (m === 0xd9) {
      if (!scans) return null;
      keep.push(b.subarray(o, o + 2));
      if (turn) keep.splice(keep[1] && keep[1][1] === 0xe0 ? 2 : 1, 0, exifTurn(turn));
      return cat(keep);
    }
    if (o + 4 > b.length) return null;
    const len = be16(b, o + 2);
    if (len < 2 || o + 2 + len > b.length) return null;
    const body = b.subarray(o + 4, o + 2 + len);
    if (m === 0xda) {
      // The scan's coded data runs to the next marker (not a stuffed 0xFF00 or a restart)
      let e = o + 2 + len;
      while (e + 1 < b.length && !(b[e] === 0xff && b[e + 1] !== 0 && !(b[e + 1] >= 0xd0 && b[e + 1] <= 0xd7))) e++;
      if (e + 1 >= b.length) return null;
      keep.push(b.subarray(o, e)); scans++; o = e; continue;
    }
    if (m === 0xe1) turn = turn || orientation(body);
    else if (JPEG_KEEP(m) || (m === 0xe2 && String.fromCharCode(...body.slice(0, 11)) === "ICC_PROFILE")) keep.push(b.subarray(o, o + 2 + len));
    o += 2 + len;
  }
  return null;
}
// Chunks a PNG (or APNG) needs to show; text, time, Exif and private chunks go
const PNG_KEEP = new Set(["IHDR", "PLTE", "IDAT", "IEND", "tRNS", "gAMA", "cHRM", "sRGB", "iCCP", "sBIT", "bKGD", "pHYs", "acTL", "fcTL", "fdAT"]);
export function cleanPng(b) {
  const keep = [b.subarray(0, 8)];
  let o = 8, end = false;
  while (o + 12 <= b.length) {
    const len = (b[o] << 24 | b[o + 1] << 16 | b[o + 2] << 8 | b[o + 3]) >>> 0, type = String.fromCharCode(...b.subarray(o + 4, o + 8));
    if (o + 12 + len > b.length) return null;
    if (PNG_KEEP.has(type)) keep.push(b.subarray(o, o + 12 + len));
    o += 12 + len;
    if (type === "IEND") { end = true; break; }
  }
  return end ? cat(keep) : null;
}
// Chunks a WebP needs; Exif, XMP, unknown chunks and bytes past its own size go
const WEBP_KEEP = new Set(["VP8 ", "VP8L", "VP8X", "ALPH", "ANIM", "ANMF", "ICCP"]);
export function cleanWebp(b) {
  const keep = [], end = Math.min(b.length, 8 + ((b[4] | b[5] << 8 | b[6] << 16 | b[7] << 24) >>> 0));
  let o = 12, vp8x = -1, pos = 12;
  while (o + 8 <= end) {
    const type = String.fromCharCode(...b.subarray(o, o + 4)), len = (b[o + 4] | b[o + 5] << 8 | b[o + 6] << 16 | b[o + 7] << 24) >>> 0, full = 8 + len + (len & 1);
    if (o + 8 + len > end) return null;
    if (WEBP_KEEP.has(type)) { if (type === "VP8X") vp8x = pos + 8; const c = b.subarray(o, Math.min(o + full, end)); keep.push(c); pos += c.length; }
    o += full;
  }
  if (!keep.length) return null;
  const out = cat([new Uint8Array(12), ...keep]);
  out.set(b.subarray(0, 4), 0); out.set(b.subarray(8, 12), 8);
  const n = out.length - 8; out[4] = n & 255; out[5] = n >> 8 & 255; out[6] = n >> 16 & 255; out[7] = n >>> 24;
  if (vp8x >= 0) out[vp8x] &= ~0x0c;
  return out;
}

// ---- Log archives: names inside a .zip or a .tar.gz ----
// A log archive holds folders and log files only: .log or .txt, maybe numbered
// (wifi.log.1), as the handheld packs them, and the board's device trees
// (.dtb, .dtbo) beside them. A link, another archive, a program, a control
// character or a path outside the folder refuses it.
const BAD = "../refused";
const badName = n => !n || /[\x00-\x1f\x7f]/.test(n) || /(^|[\\/])\.\.([\\/]|$)/.test(n) || /^([\\/]|[A-Za-z]:)/.test(n)
  || (!/[\\/]$/.test(n) && !/(\.(log|txt)(\.\d{1,3})?|\.dtbo?)$/i.test(n));

// Names in a .zip, from its index. The files must follow each other from the
// start to the index with no gap and none unlisted, and no entry may carry a
// second name (a Unicode Path field) that unzip tools would use instead.
function zipNames(b) {
  // The central directory's end, within the last 64 KB
  let e = -1;
  for (let i = b.length - 22; i >= Math.max(0, b.length - 65557); i--) if (b[i] === 0x50 && b[i + 1] === 0x4b && b[i + 2] === 5 && b[i + 3] === 6) { e = i; break; }
  if (e < 0) return null;
  const r16 = o => b[o] | b[o + 1] << 8, r32 = o => (b[o] | b[o + 1] << 8 | b[o + 2] << 16 | b[o + 3] << 24) >>> 0;
  const extraHasPath = (o, n) => { for (let k = o; k + 4 <= o + n; k += 4 + r16(k + 2)) if (r16(k) === 0x7075) return true; return false; };
  const count = r16(e + 10), cdAt = r32(e + 16), names = [], spans = [];
  // One archive, not split; the record is the file's last bytes; the index fills the space before it
  if (count > 5000 || cdAt > e || r16(e + 4) || r16(e + 6) || r16(e + 8) !== count || e + 22 + r16(e + 20) !== b.length || cdAt + r32(e + 12) !== e) return null;
  let o = cdAt;
  for (let i = 0; i < count; i++) {
    if (o + 46 > b.length || r32(o) !== 0x02014b50) return null;
    const flags = r16(o + 8), csize = r32(o + 20), nl = r16(o + 28), xl = r16(o + 30), cl = r16(o + 32);
    if (o + 46 + nl + xl > b.length || csize === 0xffffffff) return null;
    const name = b.subarray(o + 46, o + 46 + nl), mode = r32(o + 38) >>> 16, at = r32(o + 42);
    // The file itself: its own name must be the index's, with no second name either
    if (at + 30 > b.length || r32(at) !== 0x04034b50) return null;
    const ln = r16(at + 26), lx = r16(at + 28);
    const same = ln === nl && at + 30 + nl <= b.length && name.every((x, k) => x === b[at + 30 + k]);
    const second = extraHasPath(o + 46 + nl, xl) || extraHasPath(at + 30 + ln, lx);
    names.push((mode & 0xf000) === 0xa000 || !same || second ? BAD : new TextDecoder().decode(name));
    let end = at + 30 + ln + lx + csize;
    // A trailer after the data (flag bit 3): 12 bytes, or 16 with its own mark
    if (flags & 8) end += end + 4 <= b.length && r32(end) === 0x08074b50 ? 16 : 12;
    spans.push([at, end]);
    o += 46 + nl + xl + cl;
  }
  if (o !== e) return null;
  spans.sort((x, y) => x[0] - y[0]);
  let pos = 0;
  for (const [a, z] of spans) { if (a !== pos) return null; pos = z; }
  if (pos !== cdAt) return null;
  return names;
}
// Names in a .tar.gz, read as it unpacks: at most 64 MB unpacked, 5000 names.
// Only files, folders and GNU long names: links, PAX records and devices refuse it.
async function tarGzNames(b) {
  const names = [], LIMIT = 64 * 1048576, LONG = 4096;
  let buf = new Uint8Array(0), skip = 0, total = 0, longName = null, zeros = 0;
  const reader = new Blob([b]).stream().pipeThrough(new DecompressionStream("gzip")).getReader();
  try {
    for (;;) {
      const { value, done } = await reader.read();
      if (done) break;
      total += value.length;
      if (total > LIMIT || names.length > 5000) return null;
      let chunk = value;
      if (skip) { const s = Math.min(skip, chunk.length); skip -= s; chunk = chunk.subarray(s); }
      buf = buf.length ? cat([buf, chunk]) : chunk;
      while (!skip && buf.length >= 512) {
        const h = buf.subarray(0, 512);
        if (h.every(x => x === 0)) { zeros++; buf = buf.subarray(512); if (zeros >= 2) return names; continue; }
        zeros = 0;
        const str = (s, n) => new TextDecoder().decode(h.subarray(s, s + n)).replace(/\0.*$/s, "");
        const size = parseInt(str(124, 12).trim() || "0", 8);
        if (Number.isNaN(size)) return null;
        const type = String.fromCharCode(h[156]), pad = Math.ceil(size / 512) * 512;
        if (!["0", "\0", "7", "5", "L"].includes(type)) { names.push(BAD); return names; }
        if (type === "L" && size > LONG) { names.push(BAD); return names; }
        if (type === "L") {
          // A GNU long name: the next block holds it
          if (buf.length < 512 + pad) break;
          longName = new TextDecoder().decode(buf.subarray(512, 512 + size)).replace(/\0.*$/s, "");
          buf = buf.subarray(512 + pad); continue;
        }
        const prefix = str(345, 155);
        const full = longName || (prefix ? prefix + "/" : "") + str(0, 100);
        names.push(type === "5" && !full.endsWith("/") ? full + "/" : full);
        longName = null;
        buf = buf.subarray(512);
        const s = Math.min(pad, buf.length); buf = buf.subarray(s); skip = pad - s;
      }
    }
  } catch { return null; }
  return names;
}
// null when the archive holds only log files and device trees; else the refusal's words
export async function archiveProblem(b, name) {
  let names = null;
  if (b[0] === 0x50 && b[1] === 0x4b) names = zipNames(b);
  else if (b[0] === 0x1f && b[1] === 0x8b) names = await tarGzNames(b);
  else return null;
  if (!names) return tr("That archive could not be read. Send the Download logs file as it came, or a .zip of the logs folder.");
  if (names.some(badName)) return tr("An archive of logs can hold only log files (.log, .txt) and device trees (.dtb, .dtbo): this one has something else, a link or a path outside its folder. Send the Download logs file as it came, or a .zip of the logs folder.");
  return null;
}

// ---- Device trees: a board's .dtb or .dtbo, as its card has it ----
// A flattened device tree (big-endian, version 17 as dtc has written it since
// 2007): its header must add up, with every block inside the size it gives,
// and only zeros after it (a copy read off a partition may be padded). 1 MB at
// most: a handheld's is about 100 KB.
const FDT_MAX = 1024 * 1024, FDT_MAGIC = 0xd00dfeed, FDT_BEGIN_NODE = 1;
export function deviceTreeProblem(b) {
  if (b.length > FDT_MAX) return tr("A device tree can be 1 MB at most.");
  const no = tr("That file is not a device tree. Send the .dtb file as it is on the card.");
  const r32 = o => (b[o] << 24 | b[o + 1] << 16 | b[o + 2] << 8 | b[o + 3]) >>> 0;
  if (b.length < 40 || r32(0) !== FDT_MAGIC) return no;
  const total = r32(4), struct = r32(8), strings = r32(12), rsv = r32(16), version = r32(20), comp = r32(24);
  if (total < 40 || total > b.length || version < 17 || comp > 17) return no;
  if (rsv < 40 || rsv + 16 > total || struct < 40 || struct + 4 > total || strings > total) return no;
  if (struct + r32(36) > total || strings + r32(32) > total) return no;
  if (r32(struct) !== FDT_BEGIN_NODE) return no;
  for (let i = total; i < b.length; i++) if (b[i]) return no;
  return null;
}
