-- The Control Room (src/control-room.js): a maintainer's machine tells the
-- Board its own queues (build slots, merge trains, a handheld in use). Each
-- machine has its own token, made on the page and kept only as its SHA-256;
-- state is its last report (JSON, checked by src/machines.js) and seen_at
-- when it came.
CREATE TABLE machines (
  id INTEGER PRIMARY KEY,
  person_id INTEGER NOT NULL REFERENCES people(id),
  name TEXT NOT NULL,
  token_hash TEXT NOT NULL UNIQUE,
  state TEXT,
  seen_at INTEGER,
  created_at INTEGER NOT NULL
);
CREATE INDEX machines_person ON machines (person_id);
