-- The Control Room's alarms as they went on and off (src/alarms.js). One
-- row for each time an alarm was on, one open row for an alarm at most.
-- machine_id is the machine whose report lit it, null for an alarm of the
-- Board or GitHub. taken_* is who handles it now: the person and their
-- tool's name. note is the last one; alarm_notes has them all.
CREATE TABLE alarms (
  id INTEGER PRIMARY KEY,
  key TEXT NOT NULL,
  machine_id INTEGER REFERENCES machines(id) ON DELETE SET NULL,
  on_since INTEGER NOT NULL,
  off_at INTEGER,
  taken_by INTEGER REFERENCES people(id),
  taken_client TEXT,
  taken_at INTEGER,
  note TEXT,
  note_at INTEGER
);
CREATE UNIQUE INDEX alarms_open ON alarms(key) WHERE off_at IS NULL;
CREATE INDEX alarms_key ON alarms(key, on_since);
-- What was done on an alarm, with the tool that did it (via, as in events)
CREATE TABLE alarm_notes (
  id INTEGER PRIMARY KEY,
  alarm_id INTEGER NOT NULL REFERENCES alarms(id) ON DELETE CASCADE,
  step TEXT NOT NULL CHECK (step IN ('take', 'note', 'release')),
  person_id INTEGER REFERENCES people(id),
  via TEXT NOT NULL,
  note TEXT NOT NULL,
  created_at INTEGER NOT NULL
);
CREATE INDEX alarm_notes_alarm ON alarm_notes(alarm_id);
CREATE INDEX alarm_notes_at ON alarm_notes(created_at);
