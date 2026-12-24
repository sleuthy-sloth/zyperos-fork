// /bug and /idea on Discord: Zyper's form (discord/worker) comes here through
// the service binding's DiscordPosts entrypoint (src/index.js), never from the
// web. It becomes a New post that waits for review, as one from the website:
// the person's own when they signed in with that Discord account (with their
// vote), else linked to the account as the imports are, so it is theirs at
// their first sign-in. The day's limit is the website's (dayLimit): a few for
// a new Discord account, more for others.
import { en } from "./i18n.js";
import { createRequest, firstStatus, addEvent, countSince, now } from "./db.js";
import { cutTitle, BODY_MAX, handhelds, addVote, dayLimit, YOUNG_DAY, DAY_POSTS } from "./requests.js";
import { waitWords } from "./limits.js";
import { withContext } from "./ctx.js";
import { currentPerson } from "./auth/session.js";

const DAY = 86400000;
// When a Discord account was made: the first 42 bits of its id, from 2015
const madeAt = id => Number((BigInt(id) >> 22n) + 1420070400000n);

export async function discordPost(env, x) {
  const db = env.DB;
  const user = x && x.user || {};
  if (!/^\d{15,25}$/.test(String(user.id || ""))) return { error: "That did not come from Discord." };
  const kind = x.kind === "bug" ? "bug" : "idea";
  const title = cutTitle(x.title);
  if (!title) return { error: "A title, please." };
  let body = String(x.body || "").trim();
  // The handheld as the Board names it; one it does not know stays in the text
  const typed = String(x.handheld || "").trim().slice(0, 60);
  const known = handhelds().find(h => h.toLowerCase() === typed.toLowerCase())
    || handhelds().find(h => typed && h.toLowerCase().replace(/\s+/g, "") === typed.toLowerCase().replace(/\s+/g, ""));
  const handheld = known || "Every handheld";
  if (typed && !known) body += `${body ? "\n\n" : ""}Handheld: ${typed}`;
  body = body.slice(0, BODY_MAX);

  const who = await db.prepare(`SELECT p.* FROM identities i JOIN people p ON p.id = i.person_id
    WHERE i.provider = 'discord' AND i.provider_id = ?`).bind(String(user.id)).first();
  if (who && (who.blocked || who.deleted_at)) return { error: "This account can't post on the Board." };
  const since = now() - DAY;
  const posted = who ? await countSince(db, "requests", who.id, since)
    : (await db.prepare("SELECT COUNT(*) AS n FROM requests WHERE origin_provider = 'discord' AND origin_id = ? AND person_id IS NULL AND created_at >= ?")
      .bind(String(user.id), since).first()).n;
  // The person as the website sees them, so a maintainer's role is as fresh as there
  const me = who && await withContext({ actAs: who.id }, () => currentPerson(new Request(env.ORIGIN + "/board"), env));
  const limit = who ? dayLimit(me || { ...who, roles: new Set() }) : now() - madeAt(user.id) < 7 * DAY ? YOUNG_DAY : DAY_POSTS;
  if (posted >= limit) {
    // The moment the oldest of those posts leaves the 24 hours
    const old = who ? await db.prepare("SELECT created_at FROM requests WHERE person_id = ? ORDER BY created_at DESC LIMIT 1 OFFSET ?").bind(who.id, limit - 1).first()
      : await db.prepare("SELECT created_at FROM requests WHERE origin_provider = 'discord' AND origin_id = ? AND person_id IS NULL ORDER BY created_at DESC LIMIT 1 OFFSET ?").bind(String(user.id), limit - 1).first();
    return { error: `That's ${limit} in the last 24 hours. Try again ${waitWords((old ? old.created_at + DAY : now()) - now())}.` };
  }

  const name = String(user.name || "someone").slice(0, 60);
  const id = await createRequest(db, { kind, title, body, handheld, person_id: who ? who.id : null, status: firstStatus(me),
    origin_provider: "discord", origin_id: String(user.id), origin_name: name });
  if (who) await addVote(db, id, who.id);
  await addEvent(db, id, en("Posted from Discord by {name}", { name: who ? who.name : name }), who ? who.id : null);
  await (await import("./meaning.js")).indexRequest(env, id);
  return { id, url: `${env.ORIGIN || "https://zyperos.com"}/board/${id}` };
}
