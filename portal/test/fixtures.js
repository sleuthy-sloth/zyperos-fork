// Small real files for upload tests: pictures with the metadata phones add,
// and archives with chosen file names
const enc = s => [...new TextEncoder().encode(s)];
const u16 = n => [(n >> 8) & 255, n & 255], u32be = n => [(n >>> 24) & 255, (n >>> 16) & 255, (n >>> 8) & 255, n & 255];
const u32le = n => [n & 255, (n >> 8) & 255, (n >> 16) & 255, (n >>> 24) & 255], u16le = n => [n & 255, (n >> 8) & 255];

// A JPEG: JFIF, then Exif (orientation and a GPS text), a comment, then the picture data
export function jpeg({ orientation = 6, gps = "GPS-21.5S-47.8W", comment = "Sami's phone" } = {}) {
  const ifd = [...u16(2), ...u16(0x0112), ...u16(3), ...u32be(1), ...u16(orientation), 0, 0, ...u16(0x8825), ...u16(4), ...u32be(1), ...u32be(38), ...u32be(0)];
  const tiff = [...enc("MM"), ...u16(42), ...u32be(8), ...ifd, ...enc(gps)];
  const app1 = [...enc("Exif"), 0, 0, ...tiff];
  const seg = (m, body) => [0xff, m, ...u16(body.length + 2), ...body];
  return new Uint8Array([0xff, 0xd8, ...seg(0xe0, [...enc("JFIF"), 0, 1, 1, 0, 0, 1, 0, 1, 0, 0]), ...seg(0xe1, app1), ...seg(0xfe, enc(comment)),
    ...seg(0xdb, new Array(67).fill(1)), ...seg(0xda, [1, 1, 0, 0, 63, 0]), 0x12, 0x34, 0xff, 0x00, 0x56, 0xff, 0xd9]);
}
// A PNG with a text chunk and a time chunk
export function png({ text = "GPS-21.5S-47.8W" } = {}) {
  const chunk = (t, d) => [...u32be(d.length), ...enc(t), ...d, 0, 0, 0, 0];
  return new Uint8Array([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, ...chunk("IHDR", [...u32be(1), ...u32be(1), 8, 2, 0, 0, 0]),
    ...chunk("tEXt", enc("Comment\0" + text)), ...chunk("tIME", [7, 234, 12, 18, 10, 0, 0]), ...chunk("IDAT", [1, 2, 3, 4]), ...chunk("IEND", [])]);
}
// A WebP with Exif and XMP chunks, flagged in its VP8X header
export function webp({ gps = "GPS-21.5S-47.8W" } = {}) {
  const chunk = (t, d) => [...enc(t), ...u32le(d.length), ...d, ...(d.length % 2 ? [0] : [])];
  const body = [...enc("WEBP"), ...chunk("VP8X", [0x0c, 0, 0, 0, 0, 0, 0, 0, 0, 0]), ...chunk("VP8 ", [1, 2, 3, 4, 5, 6]), ...chunk("EXIF", enc(gps)), ...chunk("XMP ", enc("<x>" + gps + "</x>"))];
  return new Uint8Array([...enc("RIFF"), ...u32le(body.length), ...body]);
}
// A .zip holding these names (empty files, stored). local: other names at the
// files themselves; hidden: files the index does not list; unicode: a second
// name in a Unicode Path field; descriptor: a trailer after each file, as the
// Mac's Compress writes
export function zip(names, { attrs = 0, local = null, hidden = [], unicode = null, descriptor = false, uncounted = [] } = {}) {
  const loc = [], central = [];
  let off = 0;
  const up = n => [...u16le(0x7075), ...u16le(5 + enc(n).length), 1, 0, 0, 0, 0, ...enc(n)];
  const entry = (n, ln, listed) => {
    const nb = enc(n), lb = enc(ln), ex = unicode && listed ? up(unicode) : [], flag = descriptor ? 8 : 0;
    const lh = [...u32le(0x04034b50), ...u16le(20), ...u16le(flag), 0, 0, 0, 0, 0, 0, ...u32le(0), ...u32le(0), ...u32le(0), ...u16le(lb.length), ...u16le(ex.length), ...lb, ...ex,
      ...(descriptor ? [...u32le(0x08074b50), ...u32le(0), ...u32le(0), ...u32le(0)] : [])];
    if (listed) central.push(...u32le(0x02014b50), ...u16le(20), ...u16le(20), ...u16le(flag), 0, 0, 0, 0, 0, 0, ...u32le(0), ...u32le(0), ...u32le(0), ...u16le(nb.length), ...u16le(ex.length), 0, 0, 0, 0, 0, 0, ...u32le(attrs), ...u32le(off), ...nb, ...ex);
    loc.push(...lh); off += lh.length;
  };
  names.forEach((n, i) => entry(n, local ? local[i] : n, true));
  hidden.forEach(n => entry(n, n, false));
  // Listed in the index but left out of its count
  uncounted.forEach(n => entry(n, n, true));
  const counted = names.length;
  return new Uint8Array([...loc, ...central, ...u32le(0x06054b50), 0, 0, 0, 0, ...u16le(counted), ...u16le(counted), ...u32le(central.length), ...u32le(off), 0, 0]);
}
// A device tree as dtc writes it (version 17): the header, an empty memory
// reserve map, a root node with a compatible, then its strings. tail: bytes
// after it, outside the size its header gives
export function dtb({ compatible = "rockchip,rk3326", tail = [] } = {}) {
  const pad4 = a => [...a, ...new Array((4 - a.length % 4) % 4).fill(0)];
  const strings = enc("compatible\0"), value = enc(compatible + "\0");
  const struct = [...u32be(1), 0, 0, 0, 0, ...u32be(3), ...u32be(value.length), ...u32be(0), ...pad4(value), ...u32be(2), ...u32be(9)];
  const rsv = 40, at = rsv + 16, strAt = at + struct.length, total = strAt + strings.length;
  const head = [0xd00dfeed, total, at, strAt, rsv, 17, 16, 0, strings.length, struct.length].flatMap(u32be);
  return new Uint8Array([...head, ...new Array(16).fill(0), ...struct, ...strings, ...tail]);
}
// Each entry a name, or { name, type, data } for a link, a PAX record or a long name
export async function tarGz(entries) {
  const blocks = [];
  for (const e of entries) {
    const { name, type = "0", data: text = "boot ok\n" } = typeof e === "string" ? { name: e } : e;
    const h = new Uint8Array(512), data = new TextEncoder().encode(text);
    h.set(enc(name).slice(0, 100), 0); h.set(enc("0000644\0"), 100); h.set(enc(data.length.toString(8).padStart(11, "0") + "\0"), 124);
    h[156] = type.charCodeAt(0); h.set(enc("ustar\0"), 257);
    blocks.push(h);
    for (let o = 0; o < data.length; o += 512) { const d = new Uint8Array(512); d.set(data.subarray(o, o + 512)); blocks.push(d); }
  }
  blocks.push(new Uint8Array(1024));
  const tar = new Uint8Array(blocks.reduce((a, b) => a + b.length, 0)); let o = 0; for (const b of blocks) { tar.set(b, o); o += b.length; }
  return new Uint8Array(await new Response(new Blob([tar]).stream().pipeThrough(new CompressionStream("gzip"))).arrayBuffer());
}

// A small MP4 (ISO BMFF): ftyp, then moov with a phone's place in udta and
// meta boxes, a track, then the media data
const u32 = n => [(n >>> 24) & 255, (n >>> 16) & 255, (n >>> 8) & 255, n & 255];
const ascii = s => [...s].map(c => c.charCodeAt(0));
export const mp4box = (type, ...parts) => { const body = parts.flatMap(p => Array.from(p)); return new Uint8Array([...u32(8 + body.length), ...ascii(type), ...body]); };
export const PLACE = "+40.7128-074.0060/";
const hdlr = h => mp4box("hdlr", u32(0), u32(0), ascii(h), new Uint8Array(12), ascii("Handler\0"));
const trak = h => mp4box("trak", mp4box("tkhd", new Uint8Array(84)), mp4box("udta", ascii("Pixel 8 Pro")), mp4box("mdia", mp4box("mdhd", new Uint8Array(24)), ...(h ? [hdlr(h)] : [])));
export function mp4({ moov = true, data = 64, tracks = ["vide", "soun"] } = {}) {
  const parts = [mp4box("ftyp", ascii("isom"), u32(512), ascii("isomavc1"))];
  if (moov) parts.push(mp4box("moov", mp4box("mvhd", new Uint8Array(100)), mp4box("udta", mp4box("©xyz", ascii(PLACE))),
    mp4box("meta", u32(0), mp4box("keys", ascii("com.apple.quicktime.location.ISO6709")), mp4box("ilst", ascii(PLACE))),
    ...tracks.map(trak)));
  // The media data as one block (a 25 MB one through a JS array is slow)
  const mdat = new Uint8Array(8 + data); mdat.set([...u32(8 + data), ...ascii("mdat")]); mdat.fill(7, 8);
  parts.push(mdat);
  const out = new Uint8Array(parts.reduce((n, p) => n + p.length, 0));
  let at = 0; for (const p of parts) { out.set(p, at); at += p.length; }
  return out;
}
