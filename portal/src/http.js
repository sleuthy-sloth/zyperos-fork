// Small pieces every page and route uses: HTML that escapes what it is
// given, responses, cookies and the same-origin check for POSTs.

class Html {
  constructor(s) { this.s = s; }
  toString() { return this.s; }
}
const ESC = { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" };
export const esc = v => String(v).replace(/[&<>"']/g, c => ESC[c]);
const part = v => v == null || v === false ? "" : v instanceof Html ? v.s : Array.isArray(v) ? v.map(part).join("") : esc(v);

// html`<p>${x}</p>`: every value is escaped unless it is html`` or raw() itself
export function html(strings, ...values) {
  let s = strings[0];
  values.forEach((v, i) => { s += part(v) + strings[i + 1]; });
  return new Html(s);
}
export const raw = s => new Html(String(s));
export const isHtml = v => v instanceof Html;

const BASE = { "x-board": "1" };
export function htmlResponse(body, status = 200, headers = {}) {
  return new Response(String(body), { status, headers: { ...BASE, "content-type": "text/html; charset=utf-8", ...headers } });
}
export function json(data, status = 200, headers = {}) {
  return new Response(JSON.stringify(data), { status, headers: { ...BASE, "content-type": "application/json", ...headers } });
}
export function redirect(to, headers = {}) {
  return new Response(null, { status: 303, headers: { ...BASE, location: to, ...headers } });
}
// A redirect that leaves a one-line message for the next page (board.js
// shows it, DESIGN.md 11.8, and Zyper in the header hops)
export function done(to, code, headers = {}) {
  const h = new Headers({ ...BASE, location: to, ...headers });
  h.append("set-cookie", `zb_ok=${code}; Path=/board; Max-Age=30; Secure; SameSite=Lax`);
  return new Response(null, { status: 303, headers: h });
}

export function withBoardHeader(r) {
  const out = new Response(r.body, r);
  out.headers.set("x-board", "1");
  return out;
}

// A POST, or any request that changes something, must come from the Board itself
export function sameOrigin(req, env) {
  if (req.method === "GET" || req.method === "HEAD") return true;
  const o = req.headers.get("Origin");
  return !!o && o === env.ORIGIN;
}

export function cookies(req) {
  const out = {};
  for (const p of (req.headers.get("Cookie") || "").split(/;\s*/)) {
    const i = p.indexOf("=");
    if (i > 0) out[p.slice(0, i)] = decodeURIComponent(p.slice(i + 1));
  }
  return out;
}
export function setCookie(name, value, { maxAge, path = "/board" } = {}) {
  return `${name}=${encodeURIComponent(value)}; Path=${path}; HttpOnly; Secure; SameSite=Lax` + (maxAge != null ? `; Max-Age=${maxAge}` : "");
}
