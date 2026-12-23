-- The Control Room's feature table marks a feature somebody said works on
-- its item (src/features.js). Its read of the Board is kept until a table it
-- reads changes (0038_reads.sql): a press of Works is such a change now.
CREATE TRIGGER IF NOT EXISTS changes_works_insert AFTER INSERT ON works BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER IF NOT EXISTS changes_works_delete AFTER DELETE ON works BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
