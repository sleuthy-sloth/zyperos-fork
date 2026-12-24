-- A reply that goes out as several messages, such as one on Discord
-- (src/decisions.js). What is asked is in reply, as { to, messages: [text] } in
-- place of text. answer_messages is the answer's own list, JSON, in the order
-- to send; answer_text has the same words as one text. NULL for a reply of one
-- text, and for every other answer.
ALTER TABLE decisions ADD COLUMN answer_messages TEXT;
