-- Rows read: D1's free plan gives 5 million a day for the whole Board, and
-- past that every read fails until midnight UTC. These indexes end the scans
-- of whole tables that ran hundreds of times a day.
-- A post's waiting drafts (reviewStates in src/zyperbot-queue.js)
CREATE INDEX IF NOT EXISTS mcp_drafts_request ON mcp_drafts(request_id, status);
-- The newest events, in order (the Control Room's log)
CREATE INDEX IF NOT EXISTS events_at ON events(created_at DESC, id DESC);
-- Asks to close: a few items, counted on each page a moderator opens
CREATE INDEX IF NOT EXISTS requests_close_ask ON requests(close_ask_at) WHERE close_ask IS NOT NULL;
-- The versions with something planned (the list's filter)
CREATE INDEX IF NOT EXISTS requests_planned_status ON requests(planned_for, status) WHERE planned_for IS NOT NULL;
-- The open pull requests, by number
CREATE INDEX IF NOT EXISTS prs_open ON prs(number) WHERE state IN ('open', 'draft');
-- The posts of the last days
CREATE INDEX IF NOT EXISTS requests_created ON requests(created_at);

-- A count that goes up at each change of what the Control Room takes from the
-- Board's own tables. It keeps that part as one value (settings,
-- control_room_board) and reads the tables again only when this count is
-- another (src/control-room.js). Triggers, so that no path that writes can be
-- forgotten: a page, a tool, a webhook, a timer, a hand on the database.
CREATE TABLE changes (id INTEGER PRIMARY KEY CHECK (id = 1), n INTEGER NOT NULL);
INSERT INTO changes (id, n) VALUES (1, 1);
CREATE TRIGGER changes_requests_insert AFTER INSERT ON requests BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_requests_update AFTER UPDATE ON requests BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_requests_delete AFTER DELETE ON requests BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_events_insert AFTER INSERT ON events BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_events_update AFTER UPDATE ON events BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_events_delete AFTER DELETE ON events BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_votes_insert AFTER INSERT ON votes BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_votes_update AFTER UPDATE ON votes BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_votes_delete AFTER DELETE ON votes BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_pending_interest_insert AFTER INSERT ON pending_interest BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_pending_interest_update AFTER UPDATE ON pending_interest BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_pending_interest_delete AFTER DELETE ON pending_interest BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_prs_insert AFTER INSERT ON prs BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_prs_update AFTER UPDATE ON prs BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_prs_delete AFTER DELETE ON prs BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_claims_insert AFTER INSERT ON claims BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_claims_update AFTER UPDATE ON claims BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_claims_delete AFTER DELETE ON claims BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_claim_people_insert AFTER INSERT ON claim_people BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_claim_people_update AFTER UPDATE ON claim_people BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_claim_people_delete AFTER DELETE ON claim_people BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_mcp_drafts_insert AFTER INSERT ON mcp_drafts BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_mcp_drafts_update AFTER UPDATE ON mcp_drafts BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_mcp_drafts_delete AFTER DELETE ON mcp_drafts BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_bot_reviews_insert AFTER INSERT ON bot_reviews BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_bot_reviews_update AFTER UPDATE ON bot_reviews BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_bot_reviews_delete AFTER DELETE ON bot_reviews BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_bot_sent_insert AFTER INSERT ON bot_sent BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_bot_sent_update AFTER UPDATE ON bot_sent BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_bot_sent_delete AFTER DELETE ON bot_sent BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_bot_tries_insert AFTER INSERT ON bot_tries BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_bot_tries_update AFTER UPDATE ON bot_tries BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_bot_tries_delete AFTER DELETE ON bot_tries BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_tickets_insert AFTER INSERT ON tickets BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_tickets_update AFTER UPDATE ON tickets BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_tickets_delete AFTER DELETE ON tickets BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_reports_insert AFTER INSERT ON reports BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_reports_update AFTER UPDATE ON reports BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_reports_delete AFTER DELETE ON reports BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
-- Whose votes count, and who is a maintainer
CREATE TRIGGER changes_people AFTER UPDATE OF seasoned_at, blocked, deleted_at ON people BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_role_insert AFTER INSERT ON role_cache BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
CREATE TRIGGER changes_role_update AFTER UPDATE OF role ON role_cache WHEN old.role IS NOT new.role BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
