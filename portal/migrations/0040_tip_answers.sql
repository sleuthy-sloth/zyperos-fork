-- Tips (src/tips.js): when the payer's own browser first opened the thank-you
-- page's form, and a tip its person chose to show as Anonymous (no name, no
-- words; state 'shown' as a named one).
ALTER TABLE tips ADD COLUMN seen_at INTEGER;   -- NULL: not opened. 0: from before this was kept, so nobody knows
ALTER TABLE tips ADD COLUMN anonymous INTEGER NOT NULL DEFAULT 0;
UPDATE tips SET seen_at = 0;
