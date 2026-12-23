-- Urgent: a maintainer's mark on an item whose work goes first in the build
-- queue (src/urgent.js). Only maintainers see it, so its history is not in
-- events, which everyone reads: urgent_marks keeps each step, who took it,
-- with which tool (via, null on the website) and why.
ALTER TABLE requests ADD COLUMN urgent INTEGER NOT NULL DEFAULT 0;
CREATE TABLE urgent_marks (
  id INTEGER PRIMARY KEY,
  request_id INTEGER NOT NULL REFERENCES requests(id) ON DELETE CASCADE,
  is_on INTEGER NOT NULL,
  why TEXT,
  person_id INTEGER REFERENCES people(id),
  via TEXT,
  created_at INTEGER NOT NULL
);
CREATE INDEX urgent_marks_request ON urgent_marks(request_id);
