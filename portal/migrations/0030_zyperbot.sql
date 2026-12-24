-- ZyperBot's first review of a new post (src/zyperbot.js): one a post, kept
-- with what it decided, what it cost, and why. A row is a post it will not
-- review again unless a maintainer asks (Review again on To review).
CREATE TABLE bot_reviews (
  request_id INTEGER PRIMARY KEY REFERENCES requests(id),
  -- accept, merge, close, ask_reporter, flag; NULL when it could not review
  action TEXT CHECK (action IN ('accept', 'merge', 'close', 'ask_reporter', 'flag')),
  why TEXT,
  -- merge: the item it goes into; close: the reason's key; ask: what it asked for
  into_id INTEGER,
  close_reason TEXT,
  needs TEXT,
  -- the items it named for the maintainer to look at (ids, comma between)
  related TEXT,
  -- why it could not review the post, or could not act on its answer
  error TEXT,
  model TEXT,
  -- its usage: input after the cache, the cached part read and written, output
  input_tokens INTEGER,
  cache_read_tokens INTEGER,
  cache_write_tokens INTEGER,
  output_tokens INTEGER,
  -- US dollars x 1,000,000, from the model's price per token
  cost_micro INTEGER,
  -- 1, or 2 for its read after the reporter answered its ask; requeued_at:
  -- when that answer came, while the post waits for that second read
  round INTEGER NOT NULL DEFAULT 1,
  requeued_at INTEGER,
  created_at INTEGER NOT NULL
);
CREATE INDEX bot_reviews_at ON bot_reviews(created_at);
-- The Message Batches out (ZyperBot sends the waiting posts as one), and
-- the posts in them; a post with solo = 1 is read alone (its batch failed,
-- ended without it, or declined it: a batch takes no fallback model)
CREATE TABLE bot_batches (
  id TEXT PRIMARY KEY,
  sent_at INTEGER NOT NULL,
  canceled_at INTEGER
);
CREATE TABLE bot_sent (
  request_id INTEGER PRIMARY KEY REFERENCES requests(id),
  batch_id TEXT,
  solo INTEGER NOT NULL DEFAULT 0,
  at INTEGER NOT NULL
);
-- Each call that got no answer (busy, down, too slow): it counts toward the
-- daily cap, and a post stops being tried after 3
CREATE TABLE bot_tries (
  id INTEGER PRIMARY KEY,
  request_id INTEGER NOT NULL REFERENCES requests(id),
  error TEXT,
  created_at INTEGER NOT NULL
);
CREATE INDEX bot_tries_at ON bot_tries(created_at);
-- Why a tool made a draft, shown beside it (ZyperBot's one line)
ALTER TABLE mcp_drafts ADD COLUMN why TEXT;
