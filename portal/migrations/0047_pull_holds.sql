-- "Not yet": a maintainer's answer to a contributor's pull request that waits
-- for us (src/pull-holds.js). One for each person and pull request, the last
-- one said. note is what they wrote beside it. seen is the time of the read of
-- GitHub that their page showed: what the contributor did after it is new, and
-- then the row waits again. undone: taken back, with the words kept for the
-- form. Each write gives the row a new id, the highest one, so the page's
-- stamp reads one row to know that something changed.
CREATE TABLE pull_holds (
  id INTEGER PRIMARY KEY,
  person_id INTEGER NOT NULL REFERENCES people(id),
  pr INTEGER NOT NULL,
  note TEXT,
  seen INTEGER NOT NULL,
  at INTEGER NOT NULL,
  undone INTEGER NOT NULL DEFAULT 0,
  UNIQUE (person_id, pr)
);
