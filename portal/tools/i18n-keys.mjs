// Every key the Board's code uses (src/i18n.js): tr("..."), trIn(code, "..."),
// tk("..."), en("...") in src/, and T("...") in the page script. A key is a
// plain double-quoted string, so it can be found without running the code.
// gen-header.mjs writes the list to src/gen/i18n-keys.js; test/i18n.test.js
// holds each language's file to it.
import { readFileSync, readdirSync, statSync } from "node:fs";
import { join, relative } from "node:path";

const CALL = /(?<![\w$.])(?:(tr|tk|en|T)\(|(trIn)\([^"()]*?,)\s*"((?:[^"\\\n]|\\.)*)"/g;

function files(dir) {
  return readdirSync(dir).flatMap(f => {
    const p = join(dir, f);
    if (statSync(p).isDirectory()) return f === "gen" ? [] : files(p);
    return p.endsWith(".js") ? [p] : [];
  });
}

export function findKeys(root) {
  const out = new Map();
  const scan = (path, client) => {
    // Comments name keys as examples: they are not uses
    const src = readFileSync(path, "utf8").split("\n").map(l => (/^\s*(\/\/|\/\*|\*)/.test(l) ? "" : l)).join("\n");
    for (const m of src.matchAll(CALL)) {
      const fn = m[1] || m[2];
      if (client !== (fn === "T")) continue;
      const key = JSON.parse(`"${m[3]}"`);
      const line = src.slice(0, m.index).split("\n").length;
      const k = out.get(key) || { key, where: [], stored: false, client: false };
      k.where.push(`${relative(root, path)}:${line}`);
      if (fn === "en") k.stored = true;
      if (fn === "T") k.client = true;
      out.set(key, k);
    }
  };
  for (const f of files(join(root, "src"))) scan(f, false);
  scan(join(root, "public/board/board.js"), true);
  return [...out.values()].sort((a, b) => a.key.localeCompare(b.key));
}
