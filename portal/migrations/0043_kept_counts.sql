-- Two facts about an item that were counted at each read, kept on the item:
-- its votes that count, and when it came to the step it is in. D1's free plan
-- gives 5 million rows read a day, and the list alone read about 2,000 to
-- count the votes of the items it shows. Triggers keep them, so no path that
-- writes can be forgotten, and the Worker from before this file goes on as it is.
ALTER TABLE requests ADD COLUMN votes_n INTEGER NOT NULL DEFAULT 0;
ALTER TABLE requests ADD COLUMN step_at INTEGER;

-- What the writes below must not do 353 times: these are made again, narrower
DROP TRIGGER changes_requests_update;
DROP TRIGGER changes_votes_insert;
DROP TRIGGER changes_votes_update;
DROP TRIGGER changes_votes_delete;
DROP TRIGGER changes_pending_interest_insert;
DROP TRIGGER changes_pending_interest_update;
DROP TRIGGER changes_pending_interest_delete;
DROP TRIGGER changes_mcp_drafts_insert;
DROP TRIGGER changes_mcp_drafts_update;
DROP TRIGGER changes_mcp_drafts_delete;

-- The rule, in one place: the votes of people not blocked, not deleted and
-- seasoned (COUNTS_NOW in src/trust.js), those from the old threads at once
-- (imported), and those that still wait for their person (pending_interest)
CREATE VIEW vote_counts AS SELECT r.id AS request_id,
  (SELECT COUNT(*) FROM votes v JOIN people p ON p.id = v.person_id WHERE v.request_id = r.id AND p.blocked = 0 AND p.deleted_at IS NULL
    AND (v.imported = 1 OR (p.seasoned_at IS NOT NULL AND p.seasoned_at <= CAST(strftime('%s', 'now') AS INTEGER) * 1000)))
  + (SELECT COUNT(*) FROM pending_interest w WHERE w.request_id = r.id AND w.vote = 1) AS n FROM requests r;

-- The step's date of today's items: the first event in their step since the
-- last one in another, or their last change for one with none
UPDATE requests SET votes_n = (SELECT n FROM vote_counts WHERE request_id = requests.id),
  step_at = COALESCE((SELECT MIN(e.created_at) FROM events e WHERE e.request_id = requests.id AND e.step = requests.status
    AND e.created_at >= COALESCE((SELECT MAX(x.created_at) FROM events x WHERE x.request_id = requests.id AND x.step IS NOT requests.status), 0)), updated_at);

-- The votes, from every write that can change them but one: time. A vote also
-- begins to count when its person's seasoned_at passes, and the Board's timer
-- counts those (countSeasoned in src/trust.js)
CREATE TRIGGER votes_n_votes_insert AFTER INSERT ON votes BEGIN
  UPDATE requests SET votes_n = (SELECT n FROM vote_counts WHERE request_id = requests.id) WHERE id = NEW.request_id; END;
CREATE TRIGGER votes_n_votes_update AFTER UPDATE ON votes BEGIN
  UPDATE requests SET votes_n = (SELECT n FROM vote_counts WHERE request_id = requests.id) WHERE id IN (OLD.request_id, NEW.request_id); END;
CREATE TRIGGER votes_n_votes_delete AFTER DELETE ON votes BEGIN
  UPDATE requests SET votes_n = (SELECT n FROM vote_counts WHERE request_id = requests.id) WHERE id = OLD.request_id; END;
CREATE TRIGGER votes_n_pending_insert AFTER INSERT ON pending_interest BEGIN
  UPDATE requests SET votes_n = (SELECT n FROM vote_counts WHERE request_id = requests.id) WHERE id = NEW.request_id; END;
CREATE TRIGGER votes_n_pending_update AFTER UPDATE ON pending_interest BEGIN
  UPDATE requests SET votes_n = (SELECT n FROM vote_counts WHERE request_id = requests.id) WHERE id IN (OLD.request_id, NEW.request_id); END;
CREATE TRIGGER votes_n_pending_delete AFTER DELETE ON pending_interest BEGIN
  UPDATE requests SET votes_n = (SELECT n FROM vote_counts WHERE request_id = requests.id) WHERE id = OLD.request_id; END;
CREATE TRIGGER votes_n_people AFTER UPDATE OF blocked, deleted_at, seasoned_at ON people
  WHEN OLD.blocked IS NOT NEW.blocked OR OLD.deleted_at IS NOT NEW.deleted_at OR OLD.seasoned_at IS NOT NEW.seasoned_at BEGIN
  UPDATE requests SET votes_n = (SELECT n FROM vote_counts WHERE request_id = requests.id) WHERE id IN (SELECT request_id FROM votes WHERE person_id = NEW.id); END;
-- The step's date: every change of status sets updated_at with it
CREATE TRIGGER step_at_insert AFTER INSERT ON requests WHEN NEW.step_at IS NULL BEGIN
  UPDATE requests SET step_at = NEW.updated_at WHERE id = NEW.id; END;
CREATE TRIGGER step_at_update AFTER UPDATE OF status ON requests WHEN OLD.status IS NOT NEW.status BEGIN
  UPDATE requests SET step_at = NEW.updated_at WHERE id = NEW.id; END;

-- A second count, id 2, for what only the Control Room's line reads and no
-- visitor's page shows, so that it ends no kept page. The table is made again
-- for its CHECK; the first count goes on from where it is
CREATE TABLE changes_was AS SELECT n FROM changes;
DROP TABLE changes;
CREATE TABLE changes (id INTEGER PRIMARY KEY CHECK (id IN (1, 2)), n INTEGER NOT NULL);
INSERT INTO changes (id, n) SELECT 1, n + 1 FROM changes_was;
INSERT INTO changes (id, n) VALUES (2, 1);
DROP TABLE changes_was;
CREATE TRIGGER changes_mcp_drafts_insert AFTER INSERT ON mcp_drafts BEGIN UPDATE changes SET n = n + 1 WHERE id = 2; END;
CREATE TRIGGER changes_mcp_drafts_update AFTER UPDATE ON mcp_drafts BEGIN UPDATE changes SET n = n + 1 WHERE id = 2; END;
CREATE TRIGGER changes_mcp_drafts_delete AFTER DELETE ON mcp_drafts BEGIN UPDATE changes SET n = n + 1 WHERE id = 2; END;
-- An item's columns, by who reads them. The visitors' pages: all that the
-- list, an item's page and its history show. A new column that one of them
-- shows goes in this list
CREATE TRIGGER changes_requests_update AFTER UPDATE OF kind, title, body, status, handheld, board, found_on, installed, restart, person_id, origin_provider, origin_id, origin_name, origin_url,
  needs_design, merged_into, close_reason, ready_in, released_in, planned_for, asked, asked_note, asked_by, asked_at, close_ask, close_ask_note, close_ask_at,
  orig_title, orig_body, created_at, updated_at ON requests BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
-- The votes only when their number is another. The triggers above write it, so
-- one vote moves the count once, and one that does not count yet not at all
CREATE TRIGGER changes_requests_votes AFTER UPDATE OF votes_n ON requests WHEN OLD.votes_n IS NOT NEW.votes_n BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
-- The line alone: a post's language was found (ZyperBot reads it next), Urgent
CREATE TRIGGER changes_requests_line AFTER UPDATE OF lang, urgent ON requests BEGIN UPDATE changes SET n = n + 1 WHERE id = 2; END;
-- Read by neither: area, crash, asked_reminded, taken_down_from, vector_at,
-- review_told_at and step_at

-- The items merged into one (its page)
CREATE INDEX requests_merged ON requests(merged_into) WHERE merged_into IS NOT NULL;
-- The newest of a step, and the most voted ideas (the README's picture)
CREATE INDEX requests_step ON requests(status, step_at);
CREATE INDEX requests_wanted ON requests(votes_n, id) WHERE kind = 'idea' AND status IN ('accepted', 'progress');
-- Whose votes begin to count (the timer)
CREATE INDEX people_seasoned ON people(seasoned_at) WHERE seasoned_at IS NOT NULL;
