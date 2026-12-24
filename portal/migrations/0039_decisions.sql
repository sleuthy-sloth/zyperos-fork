-- What a maintainer's coding session asks that maintainer, and the answer
-- (src/decisions.js). A row is one decision. facts, answers and reply are
-- JSON: { changes, breaks, touches, undo, more: [{ label, value }] },
-- [{ key, label }] and { to, text, exchange: [{ name, at, text, me }] }.
-- version goes up with each change of what is asked. answer, answer_text and
-- answer_version are the last answer given: it counts while state is not
-- open. client is the tool's name, which it gives itself, for the page;
-- client_id is its sign-in's, which says whose decision it is. session is the app's id of the session that asks.
CREATE TABLE decisions (
  id INTEGER PRIMARY KEY,
  person_id INTEGER NOT NULL REFERENCES people(id),
  client TEXT NOT NULL,
  client_id TEXT NOT NULL,
  session TEXT,
  kind TEXT NOT NULL CHECK (kind IN ('reply', 'approve', 'choice', 'board', 'session')),
  level INTEGER NOT NULL CHECK (level IN (1, 2, 3)),
  rank INTEGER NOT NULL CHECK (rank IN (0, 1, 2)),
  who TEXT NOT NULL,
  since INTEGER NOT NULL,
  question TEXT NOT NULL,
  facts TEXT NOT NULL,
  answers TEXT NOT NULL,
  reply TEXT,
  url TEXT,
  version INTEGER NOT NULL DEFAULT 1,
  state TEXT NOT NULL DEFAULT 'open' CHECK (state IN ('open', 'answered', 'work', 'done', 'withdrawn')),
  answer TEXT,
  answer_text TEXT,
  answer_version INTEGER,
  answered_at INTEGER,
  note TEXT,
  created_at INTEGER NOT NULL,
  changed_at INTEGER NOT NULL,
  closed_at INTEGER
);
-- Those that are not closed, and those that closed in the last day: the page
-- reads both each time, so each has an index of its own
CREATE INDEX decisions_live ON decisions(person_id) WHERE closed_at IS NULL;
CREATE INDEX decisions_closed ON decisions(person_id, closed_at) WHERE closed_at IS NOT NULL;
-- Each step of a decision: who took it, and through what (via: a tool's name,
-- or 'browser' for the person's own page). The newest one of a person is part
-- of the page's stamp
CREATE TABLE decision_steps (
  id INTEGER PRIMARY KEY,
  decision_id INTEGER NOT NULL REFERENCES decisions(id) ON DELETE CASCADE,
  person_id INTEGER NOT NULL REFERENCES people(id),
  step TEXT NOT NULL CHECK (step IN ('ask', 'revise', 'answer', 'undo', 'work', 'done', 'withdraw')),
  via TEXT NOT NULL,
  version INTEGER NOT NULL,
  answer TEXT,
  note TEXT,
  created_at INTEGER NOT NULL
);
CREATE INDEX decision_steps_person ON decision_steps(person_id, id);
CREATE INDEX decision_steps_decision ON decision_steps(decision_id);
