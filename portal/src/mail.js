// The Board's emails, updates and sign-in links: through Resend when its key
// is set (RESEND_KEY; its free plan sends to anyone, 100 a day), else through
// Cloudflare's Email Service when SEND_EMAIL is "on".
export const mailOn = env => !!env.RESEND_KEY || env.SEND_EMAIL === "on";

export async function sendMail(env, { to, from, subject, text, html }) {
  if (!env.RESEND_KEY) return env.EMAIL.send({ to, from, subject, text, html });
  const r = await fetch("https://api.resend.com/emails", {
    method: "POST",
    // Resend refuses a request with no User-Agent
    headers: { Authorization: "Bearer " + env.RESEND_KEY, "content-type": "application/json", "User-Agent": "zyper-board" },
    body: JSON.stringify({ from: `${from.name} <${from.email}>`, to: [to], subject, text, html }),
    signal: AbortSignal.timeout(10000),
  });
  if (r.ok) return;
  // The error's name only (daily_quota_exceeded...): its message can hold the address
  const e = await r.json().catch(() => ({}));
  throw Object.assign(new Error(`Resend ${r.status} ${String(e.name || "").replace(/[^a-z_]/g, "")}`), { status: r.status });
}
