-- What the list shows beside an item, kept on the item as its votes are
-- (0043): its comments, who is interested, and whether its fix is merged. The
-- list counted each of them for each item, 1,880 rows for 225 items.
ALTER TABLE requests ADD COLUMN comments_n INTEGER NOT NULL DEFAULT 0;
ALTER TABLE requests ADD COLUMN looking_n INTEGER NOT NULL DEFAULT 0;
ALTER TABLE requests ADD COLUMN fixed INTEGER NOT NULL DEFAULT 0;

-- The rules, in one place: comments not hidden; the interest of people not
-- blocked and not deleted; fixed when a pull request that fixes it is merged
-- and none that is linked to it, a part of it too, is still open or a draft
-- (inMain in src/db.js)
CREATE VIEW item_counts AS SELECT r.id AS request_id,
  (SELECT COUNT(*) FROM comments c WHERE c.request_id = r.id AND c.hidden = 0) AS comments,
  (SELECT COUNT(*) FROM interest i JOIN people p ON p.id = i.person_id WHERE i.request_id = r.id AND p.blocked = 0 AND p.deleted_at IS NULL) AS looking,
  (SELECT SUM(x.rel = 'fixes' AND x.state = 'merged') > 0 AND SUM(x.state IN ('open', 'draft')) = 0 FROM prs x WHERE x.request_id = r.id) AS fixed FROM requests r;
UPDATE requests SET (comments_n, looking_n, fixed) = (SELECT comments, looking, COALESCE(fixed, 0) FROM item_counts WHERE request_id = requests.id);

CREATE TRIGGER comments_n_insert AFTER INSERT ON comments BEGIN
  UPDATE requests SET comments_n = (SELECT comments FROM item_counts WHERE request_id = requests.id) WHERE id = NEW.request_id; END;
CREATE TRIGGER comments_n_update AFTER UPDATE OF request_id, hidden ON comments BEGIN
  UPDATE requests SET comments_n = (SELECT comments FROM item_counts WHERE request_id = requests.id) WHERE id IN (OLD.request_id, NEW.request_id); END;
CREATE TRIGGER comments_n_delete AFTER DELETE ON comments BEGIN
  UPDATE requests SET comments_n = (SELECT comments FROM item_counts WHERE request_id = requests.id) WHERE id = OLD.request_id; END;
CREATE TRIGGER looking_n_insert AFTER INSERT ON interest BEGIN
  UPDATE requests SET looking_n = (SELECT looking FROM item_counts WHERE request_id = requests.id) WHERE id = NEW.request_id; END;
CREATE TRIGGER looking_n_update AFTER UPDATE OF request_id, person_id ON interest BEGIN
  UPDATE requests SET looking_n = (SELECT looking FROM item_counts WHERE request_id = requests.id) WHERE id IN (OLD.request_id, NEW.request_id); END;
CREATE TRIGGER looking_n_delete AFTER DELETE ON interest BEGIN
  UPDATE requests SET looking_n = (SELECT looking FROM item_counts WHERE request_id = requests.id) WHERE id = OLD.request_id; END;
CREATE TRIGGER looking_n_people AFTER UPDATE OF blocked, deleted_at ON people
  WHEN OLD.blocked IS NOT NEW.blocked OR OLD.deleted_at IS NOT NEW.deleted_at BEGIN
  UPDATE requests SET looking_n = (SELECT looking FROM item_counts WHERE request_id = requests.id) WHERE id IN (SELECT request_id FROM interest WHERE person_id = NEW.id); END;
CREATE TRIGGER fixed_insert AFTER INSERT ON prs BEGIN
  UPDATE requests SET fixed = (SELECT COALESCE(fixed, 0) FROM item_counts WHERE request_id = requests.id) WHERE id = NEW.request_id; END;
CREATE TRIGGER fixed_update AFTER UPDATE OF request_id, rel, state ON prs BEGIN
  UPDATE requests SET fixed = (SELECT COALESCE(fixed, 0) FROM item_counts WHERE request_id = requests.id) WHERE id IN (OLD.request_id, NEW.request_id); END;
CREATE TRIGGER fixed_delete AFTER DELETE ON prs BEGIN
  UPDATE requests SET fixed = (SELECT COALESCE(fixed, 0) FROM item_counts WHERE request_id = requests.id) WHERE id = OLD.request_id; END;

-- The posts of the last days that players made themselves (POSTED in
-- src/control-room.js): not what was moved here, which was most of them
DROP INDEX requests_created;
CREATE INDEX requests_posted ON requests(created_at, status, kind, handheld) WHERE origin_provider IS NULL OR (origin_provider = 'discord' AND origin_url IS NULL);
-- Released with a plan and no version yet: a few at a time, on the line
CREATE INDEX requests_out ON requests(id) WHERE status = 'released' AND planned_for IS NOT NULL AND released_in IS NULL;
-- What came in a version (its page, the MCP's version)
CREATE INDEX requests_released ON requests(released_in) WHERE released_in IS NOT NULL;
-- What waits for its person's next email (the timer)
CREATE INDEX updates_unsent ON updates(person_id, created_at) WHERE sent = 0;
