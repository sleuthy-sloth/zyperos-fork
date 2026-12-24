-- The Control Room asks each 15 seconds if anything changed (stamp in
-- src/control-room.js): the newest change of an item is one row of this
-- index, not a read of every item.
CREATE INDEX IF NOT EXISTS requests_updated ON requests(updated_at);
