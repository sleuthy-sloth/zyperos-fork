// A maintainer's tool on the Control Room's alarms (src/alarms.js). Nobody
// else reads these, so they are no public change: they run at once, with no
// draft, and each is kept with the tool's name.
import { ALARM_KEYS, NOTE_MAX, takeAlarm, noteAlarm, releaseAlarm } from "../alarms.js";
import { recordAlarms } from "../control-room.js";

const input = { type: "object", properties: { key: { type: "string", enum: ALARM_KEYS, description: "The alarm's key, as control_room gives it" }, note: { type: "string", maxLength: NOTE_MAX } }, required: ["key", "note"], additionalProperties: false };
const tool = (name, title, description, run) => ({ name, title, description, scope: "write", maint: true, input, run: ({ env, person, client, args }) => run(env, person, client, String(args.key ?? ""), args.note) });

export const ALARM_TOOLS = [
  tool("take_alarm", "Take an alarm", "Maintainers: say that you handle an alarm of the Control Room that is on, with a note on what you do first. The Control Room shows your tool's name and the note. Refused while another tool holds it and its last note is under 30 minutes old, so write a note at least that often.",
    async (env, person, client, key, note) => {
      // An alarm that a maintainer sees may be newer than the last timer or report
      await recordAlarms(env);
      return takeAlarm(env, person, client, key, note);
    }),
  tool("alarm_note", "Write on an alarm", "Maintainers: add a note to an alarm that you took: what you found, what you did. At most 300 characters. It works after the alarm went off too.", noteAlarm),
  tool("release_alarm", "Let an alarm go", "Maintainers: let go of an alarm that you took, with a last note: how it was fixed, or the one decision it needs from a maintainer, as \"needs <their first name>: <the decision>\": it then waits in their For you lane while the alarm is on.", releaseAlarm),
];
