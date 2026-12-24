-- Tips (src/tips.js). Kept: what was paid and when, and only what the person
-- chose to give afterwards. No email, no name from Stripe, no card.
-- ref is the SHA-256 of a secret that only the payer's browser holds, so a
-- copy of this table, or of any address, opens nobody's thank-you page.
CREATE TABLE tips (
  id INTEGER PRIMARY KEY,
  session_id TEXT UNIQUE,            -- Stripe's Checkout Session; none for one added by hand
  payment_id TEXT,                   -- its payment, to know a refund
  customer_id TEXT,                  -- a monthly tip's: its session has no payment to know a refund by
  ref TEXT,
  amount INTEGER NOT NULL,           -- in the currency's smallest unit
  currency TEXT NOT NULL,
  monthly INTEGER NOT NULL DEFAULT 0,
  paid_at INTEGER NOT NULL,
  day_known INTEGER NOT NULL DEFAULT 1,
  answered_at INTEGER,               -- the thank-you page's form, sent once
  name TEXT,
  words TEXT,
  state TEXT NOT NULL DEFAULT 'private' CHECK (state IN ('private', 'asked', 'shown', 'hidden')),
  want_role INTEGER NOT NULL DEFAULT 0,
  person_id INTEGER REFERENCES people(id),  -- who took the Discord role; one for a payment
  granted_at INTEGER,                -- when Discord gave the role
  refunded_at INTEGER
);
CREATE INDEX tips_ref ON tips(ref);
CREATE INDEX tips_payment ON tips(payment_id);
CREATE INDEX tips_customer ON tips(customer_id);
CREATE INDEX tips_shown ON tips(state, paid_at);
