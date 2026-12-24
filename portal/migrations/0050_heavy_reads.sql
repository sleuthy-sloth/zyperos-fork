-- The last two calls that read hundreds of rows at a time.
--
-- 1. A search for similar items (src/words.js) read every item's words each
-- time. Now they are kept outside the database, and a search asks only for the
-- items that changed since: words_v goes up with each change of what a search
-- uses, and the highest one is the newest. 0: as this file found it.
ALTER TABLE requests ADD COLUMN words_v INTEGER NOT NULL DEFAULT 0;
CREATE INDEX requests_words ON requests(words_v);
CREATE TRIGGER words_v_insert AFTER INSERT ON requests BEGIN
  UPDATE requests SET words_v = (SELECT MAX(words_v) FROM requests) + 1 WHERE id = NEW.id; END;
CREATE TRIGGER words_v_update AFTER UPDATE OF title, body, status, kind, handheld, close_reason, votes_n ON requests
  WHEN OLD.title IS NOT NEW.title OR OLD.body IS NOT NEW.body OR OLD.status IS NOT NEW.status OR OLD.kind IS NOT NEW.kind
    OR OLD.handheld IS NOT NEW.handheld OR OLD.close_reason IS NOT NEW.close_reason OR OLD.votes_n IS NOT NEW.votes_n BEGIN
  UPDATE requests SET words_v = (SELECT MAX(words_v) FROM requests) + 1 WHERE id = NEW.id; END;
-- The Board deletes no item. When a hand does, and it was the newest change,
-- another takes its place, so no number is given twice. (The item itself can
-- stay in a search for a day, until the copies of its words are made anew)
CREATE TRIGGER words_v_delete AFTER DELETE ON requests WHEN OLD.words_v > (SELECT COALESCE(MAX(words_v), 0) FROM requests) BEGIN
  UPDATE requests SET words_v = OLD.words_v + 1 WHERE id = (SELECT MAX(id) FROM requests); END;

-- 2. What happened on a person's items (src/mcp/happened.js) read all that ever
-- did. By time, for a tool that asks often (events_at is there, 0038), and by
-- item and time for a longer look back (comments_request and events_request are)
CREATE INDEX comments_at ON comments(created_at);
CREATE INDEX media_at ON media(created_at);
CREATE INDEX media_request ON media(request_id, created_at);
CREATE INDEX interest_at ON interest(created_at);
-- Whose claims: the table's own key begins with the item
CREATE INDEX claim_people_person ON claim_people(person_id);
