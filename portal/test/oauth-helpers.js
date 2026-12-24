// A tool's whole sign-in, for tests: register, consent as a person, exchange the code.
import { call } from "./helpers.js";

const REDIRECT = "http://localhost:5555/callback";
export async function toolToken(cookie, { approve = false, approveNow = false, name = "Claude Code" } = {}) {
  const reg = await call("/board/oauth/register", { method: "POST", headers: { "content-type": "application/json", Origin: "" },
    body: JSON.stringify({ client_name: name, redirect_uris: [REDIRECT], token_endpoint_auth_method: "none", grant_types: ["authorization_code", "refresh_token"], response_types: ["code"] }) });
  const client = (await reg.json()).client_id;
  const verifier = "verifier-" + "x".repeat(48);
  const d = new Uint8Array(await crypto.subtle.digest("SHA-256", new TextEncoder().encode(verifier)));
  const challenge = btoa(String.fromCharCode(...d)).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
  const url = "/board/oauth/authorize?" + new URLSearchParams({ response_type: "code", client_id: client, redirect_uri: REDIRECT, scope: "board:read", state: "s",
    code_challenge: challenge, code_challenge_method: "S256", resource: "https://zyperos.com/board/mcp" });
  const page = await call(url, { cookie });
  const html = await page.text();
  const handle = html.match(/name="handle" value="([^"]+)"/)[1];
  const bind = page.headers.getSetCookie().map(c => c.split(";")[0]).join("; ");
  const ok = await call("/board/oauth/authorize", { method: "POST", cookie: [cookie, bind].join("; "), form: { handle, action: "allow", ...(approve ? { approve: "1" } : {}), ...(approveNow ? { approve_now: "1" } : {}) } });
  const code = new URL(ok.headers.get("location")).searchParams.get("code");
  const tok = await call("/board/oauth/token", { method: "POST", headers: { "content-type": "application/x-www-form-urlencoded", Origin: "" },
    body: new URLSearchParams({ grant_type: "authorization_code", code, redirect_uri: REDIRECT, client_id: client, code_verifier: verifier, resource: "https://zyperos.com/board/mcp" }).toString() });
  return (await tok.json()).access_token;
}

// One JSON-RPC call to /board/mcp
let n = 0;
export async function rpc(token, method, params = {}, { session, raw, envOver } = {}) {
  const h = { "content-type": "application/json", accept: "application/json, text/event-stream", authorization: "Bearer " + token, Origin: "" };
  if (session) h["mcp-session-id"] = session;
  const r = await call("/board/mcp", { method: "POST", headers: h, envOver, body: raw !== undefined ? raw : JSON.stringify({ jsonrpc: "2.0", id: ++n, method, params }) });
  return r;
}
export async function session(token, caps = {}) {
  const r = await rpc(token, "initialize", { protocolVersion: "2025-06-18", capabilities: caps, clientInfo: { name: "test", version: "1" } });
  return { id: r.headers.get("mcp-session-id"), body: await r.json() };
}
export async function tool(token, sid, name, args = {}, o = {}) {
  const r = await rpc(token, "tools/call", { name, arguments: args }, { session: sid, ...o });
  const j = await r.json();
  return j.result ? { ...j.result, data: j.result.structuredContent } : j;
}
