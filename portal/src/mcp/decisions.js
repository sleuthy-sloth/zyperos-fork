// A maintainer's tools for what only that maintainer decides (src/decisions.js):
// a session asks here, and the row waits in the Control Room's For you lane.
// No tool answers one, takes an answer back or changes it: only the person's
// own browser does. These touch the person's own decisions and nothing public,
// so they run at once, with no draft.
import { ask, decision, myDecisions, revise, progress, withdraw, KINDS, RANK_WORDS, LIMITS } from "../decisions.js";

const id = { type: "integer", description: "The decision's id" }, str = (max, description) => ({ type: "string", maxLength: max, description });
const pair = (a, max) => ({ type: "object", properties: { ...a, value: { type: "string", maxLength: max } }, required: [...Object.keys(a), "value"], additionalProperties: false });
const WHAT = {
  kind: { type: "string", enum: KINDS, description: "reply: a text that goes out in the maintainer's name. approve: a step to do or not. choice: one of several ways. board: a change on the Board. session: it can only be answered in your session" },
  level: { type: "integer", enum: [1, 2, 3], description: "1: a reply, or a choice with no risk. 2: a merge, a migration, a deploy, a release, a card write, a delete, or anything that touches production or cannot be undone. 3: answered in your session" },
  who: str(LIMITS.who, "Who waits for this: a contributor's name, a train, a page"),
  since: { type: "string", description: "Since when they wait, an ISO time. Now, when left out" },
  rank: { type: "string", enum: RANK_WORDS, description: "contributor: someone outside waits. line: it holds a train, the queue or a release. rest: anything else" },
  question: str(LIMITS.question, "The question, one line that can be answered with no other reading"),
  facts: { type: "object", description: "What the maintainer reads before the answer. Level 2 needs all four of changes, breaks, touches and undo",
    properties: { changes: str(LIMITS.fact, "What changes"), breaks: str(LIMITS.fact, "What can break"), touches: str(LIMITS.fact, "Who and how much it touches"), undo: str(LIMITS.fact, "How to undo it"),
      more: { type: "array", maxItems: LIMITS.more, items: pair({ label: { type: "string", maxLength: LIMITS.label } }, LIMITS.fact) } }, additionalProperties: false },
  answers: { type: "array", maxItems: LIMITS.answers, description: "The options, the one you suggest first: the page has it picked and marked as suggested. Level 1 and 2 need at least two, that differ. A reply has Send it and Do not send when you give none; the first one of a reply is the one that sends", items: { type: "object", properties: { key: { type: "string", pattern: "^[a-z0-9_-]{1,24}$" }, label: { type: "string", maxLength: LIMITS.answer } }, required: ["key", "label"], additionalProperties: false } },
  why: str(LIMITS.why, "Why you suggest the first answer, one line that is shown under it. Needed at level 1 and 2"),
  reply: { type: "object", description: "For the kind reply: to whom, where it goes, the exact text, and the messages it answers, the oldest first (me: true for the maintainer's own)",
    properties: { to: str(LIMITS.to), url: str(LIMITS.url), text: str(LIMITS.text), exchange: { type: "array", maxItems: LIMITS.exchange, items: { type: "object", properties: { name: { type: "string" }, at: { type: "string" }, text: { type: "string", maxLength: LIMITS.message }, me: { type: "boolean" } }, required: ["name", "text"], additionalProperties: false } } }, additionalProperties: false },
  url: str(LIMITS.url, "A link to look at first, such as the pull request"),
  session: str(LIMITS.session, "Your own session's id, as control_room lists it (local_...). The row then names your session and takes the place of its own row"),
};
const tool = (name, scope, title, description, properties, required, run) => ({ name, title, description, scope, maint: true, input: { type: "object", properties, required, additionalProperties: false },
  run: ({ env, ctx, person, client, args }) => run(env, person, { id: String((ctx.auth && ctx.auth.clientId) || ""), name: client }, args) });

export const DECISION_TOOLS = [
  tool("ask", "write", "Ask for a decision", "Maintainers: ask this maintainer for a decision. It waits in the For you lane of their Control Room until they answer it there, and the answer comes back with decision or my_decisions. Only they can answer, in their own browser: never press its buttons for them. Give a few options, the one you suggest first, and why. They can add their thoughts to the answer, or send only those: that approves nothing. For a reply, the text that they send back is the text to send, to the letter.", WHAT, ["kind", "level", "who", "question"], ask),
  tool("decision", "read", "Read a decision", "Maintainers: the state of one of your decisions (open, answered, answered with a note, in work, done, withdrawn, expired), its answer, and maintainer_note, what they wrote beside it. \"Answered with a note\" has no answer and approves nothing: read maintainer_note, then revise to ask again, or withdraw. An answer here can still be taken back: take it with decision_progress before you act.", { id }, ["id"], (env, person, by, a) => decision(env, person, by, a.id)),
  tool("my_decisions", "read", "Your open decisions", "Maintainers: the decisions that your tool asked and that are not done, with the answers and the thoughts (maintainer_note) that wait for you. session: only those of one session.", { session: WHAT.session }, [], (env, person, by, a) => myDecisions(env, person, by, a.session)),
  tool("decision_progress", "write", "Take an answer, or say it is done", "Maintainers: with \"in work\" you take the answer of your decision, just before you act; it is refused when the answer was taken back, when what you asked changed since, or when it is more than a day old, and then you do not act. Act only on the answer that this returns; it is given once, and a second call only writes the note. It has maintainer_note when they wrote something beside the answer: follow it too. Thoughts with no answer cannot be taken, nor be done: revise or withdraw. With \"done\" you say that it is done, or that the answer leaves nothing to do. The note is shown on its row.", { id, state: { type: "string", enum: ["in work", "done"] }, note: str(LIMITS.note, "What you do or did, one line") }, ["id", "state"], progress),
  tool("withdraw", "write", "Withdraw a decision", "Maintainers: take back a decision that is not needed any more, with why. Not one whose answer you took.", { id, why: str(LIMITS.note) }, ["id", "why"], withdraw),
  tool("revise", "write", "Change a decision", "Maintainers: change what you ask: the fields you give replace the old ones. An answer that you did not take yet counts no more, and the row says that it changed. After thoughts with no answer it asks again, also with the same fields.", { id, ...WHAT }, ["id"], revise),
];
