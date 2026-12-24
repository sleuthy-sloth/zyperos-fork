-- The language a person reads the Board in (src/i18n.js): the language
-- switch's pick, else the one their browser asked for when they signed in.
-- Zyper's messages and the Board's emails to them are written in it.
ALTER TABLE people ADD COLUMN lang TEXT;
