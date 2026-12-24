-- A coding tool's link to one log (log_links in src/mcp/tools.js): it opens
-- that one file for the person who asked, with no website sign-in, until it
-- runs out ten minutes later. The download checks their rights again (the
-- same rules as the item's page), so a link outlives no block or lost claim.
-- Only the token's hash is kept, as for sign-in sessions.
CREATE TABLE log_links (
  token_hash TEXT PRIMARY KEY,
  key TEXT NOT NULL,
  person_id INTEGER NOT NULL REFERENCES people(id),
  expires_at INTEGER NOT NULL
);
