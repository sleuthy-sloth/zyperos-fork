-- A decision's suggestion and the person's own words (src/decisions.js). why
-- is one line from the session: why it suggests the first of its answers. A
-- row from before has none. answer_note is what the person wrote beside the
-- answer; with no answer beside it, it is all they sent, and it approves
-- nothing. note stays the session's word on its progress.
ALTER TABLE decisions ADD COLUMN why TEXT;
ALTER TABLE decisions ADD COLUMN answer_note TEXT;
