-- The later months of a monthly tip (src/tips.js). tips keeps its first
-- payment, with what the person answered; each payment after it is a row here,
-- so the money counts each month and the number of tips does not.
ALTER TABLE tips ADD COLUMN subscription_id TEXT;  -- Stripe's subscription; NULL: one-time, or from before this was kept
CREATE TABLE tip_months (
  invoice_id TEXT PRIMARY KEY,       -- Stripe's invoice: one row, however often it tells of it
  tip_id INTEGER NOT NULL REFERENCES tips(id),
  payment_id TEXT,                   -- its payment, where Stripe's message names it
  amount INTEGER NOT NULL,           -- in the currency's smallest unit
  currency TEXT NOT NULL,
  paid_at INTEGER NOT NULL,
  refunded_at INTEGER
);
CREATE INDEX tip_months_tip ON tip_months(tip_id);
