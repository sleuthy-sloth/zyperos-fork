-- Updates that join (src/notify.js): the same person's same step on the same
-- post (join_key, for now the logs they add) is one line while the reader has
-- not seen it and it is under an hour old; n is how many it holds.
ALTER TABLE updates ADD COLUMN join_key TEXT;
ALTER TABLE updates ADD COLUMN n INTEGER NOT NULL DEFAULT 1;
CREATE INDEX updates_join ON updates (person_id, request_id, join_key, seen);
