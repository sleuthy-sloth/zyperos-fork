// The maintainers' standing decisions, which ZyperBot follows when it reviews a new post
// (src/zyperbot.js): one line each, with the Board item that holds it. Edit
// this list when a decision changes; the next review reads it.
export const DECISIONS = [
  "Device sleep mode (standby: the screen off and the handheld kept on, woken with a button): no (#237). ZyperOS saves and turns off instead: POWER during a game saves it, and the next start goes straight back into it.",
  "Pick a port (or a J2ME game) up after power off, as games do: yes, through save states for ports (#80). A post that asks for sleep, suspend or resume for ports wants #80.",
  "Support for a handheld game console ZyperOS does not run on yet: yes, it goes on the Board for people to vote (#291). Accept it. Each model is an item of its own: merge only into an item for the same model.",
  "A version of ZyperOS for a Raspberry Pi, a PC or other hardware that is not a handheld: not planned (#270).",
];
