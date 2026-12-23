// A tool acts through the website's own handlers, as its person: the same
// rules, limits and checks, because it is the same code. The person comes
// from the tool's OAuth grant (never from the request), kept in this call's
// context, where currentPerson finds it; "via <tool>" goes into the history.
import { withContext } from "../ctx.js";
import { pagesChanged } from "../db.js";
import { markRemoved, onlyAdds } from "../removed.js";

const h1 = html => ((html.match(/<h1[^>]*>([^]*?)<\/h1>/) || [])[1] || "").replace(/<[^>]+>/g, "").trim();

// handler(req, env, ctx) is a website handler; fields are its form fields.
// Returns { ok: true, location, code } or { ok: false, status, error }.
export async function act(env, ctx, person, via, handler, path, fields = {}, okIf = null) {
  const req = new Request(env.ORIGIN + path, { method: "POST", body: new URLSearchParams(fields),
    headers: { "content-type": "application/x-www-form-urlencoded", Origin: env.ORIGIN } });
  const id = typeof person === "number" ? person : person.id;
  const adds = onlyAdds(path);
  let res;
  try { res = await withContext({ actAs: id, via }, () => handler(req, env, ctx)); } catch (e) {
    // It may have ended after the part that removes
    if (!adds) await markRemoved(env);
    throw e;
  }
  // A change a tool made, as one on the website, makes visitors' kept pages old
  if (res.status < 400 && !/^\/board\/signin/.test(res.headers.get("location") || "")) await pagesChanged(env, { adds });
  const code = ((res.headers.get("set-cookie") || "").match(/zb_ok=([\w-]+)/) || [])[1] || null;
  const location = res.headers.get("location");
  if (res.status >= 300 && res.status < 400 && location && !location.startsWith("/board/signin")) {
    // A refusal that sends back with a toast code ("not-version"), not a page
    if (code && /^not-/.test(code)) return { ok: false, status: 400, error: code };
    // A handler that did the thing says so with its toast code; a plain
    // redirect is the website quietly refusing (already claimed, not ready)
    if (!code && !(okIf && okIf(location))) return { ok: false, status: 409, error: "That did not change anything: the item may not allow it now." };
    return { ok: true, location, code };
  }
  const text = res.status >= 300 && res.status < 400 ? "" : await res.text();
  return { ok: false, status: res.status >= 400 ? res.status : 403, error: h1(text) || "Not allowed" };
}
