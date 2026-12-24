import { applyD1Migrations } from "cloudflare:test";
import { env } from "cloudflare:workers";
import { READS } from "../src/reads.js";

await applyD1Migrations(env.DB, env.TEST_MIGRATIONS);

// A test's request ends when all it left behind has ended, so the day's reads
// do not wait for their time to be written (src/reads.js)
READS.waits = false;
