/* SPDX-License-Identifier: GPL-3.0-or-later */
/* See rule.h. */
#include "rule.h"

#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned nz(unsigned t) { return t ? t : 1; }

int ur_grant(ur_state *s, unsigned plug)
{
	if (!plug || plug != s->plug || !s->can_ask)
		return 0;
	s->granted = plug;
	s->paused = 0;          /* the player said: a pause has done its work */
	return 1;
}

int ur_decide(ur_state *s, const ur_sense *in, unsigned now, unsigned *again)
{
	int cond;

	*again = 0;
	if (!s->started) {
		s->started = 1;
		s->start = now;
		s->pin_was = 0;
	}
	/* The pin going to "wants power" is a new plug: a number of its own,
	 * nothing granted and nothing known about it yet */
	if (in->pin == 1 && s->pin_was != 1) {
		s->plug++;
		if (!s->plug) s->plug = 1;
		s->granted = 0;
		s->computer = 0;
		s->since = 0;
	}
	if (in->pin != 1)
		s->granted = 0;
	s->pin_was = in->pin;
	/* A computer on the bus: this plug is a computer's until it ends, and
	 * Automatic pauses until the port has rested empty */
	if (in->computer)
		s->computer = s->paused = 1;
	if (in->pin == 0 && in->vbus == 0) {
		if (!s->empty_since) s->empty_since = nz(now);
		if (s->paused && now - s->empty_since >= UR_REST_MS) s->paused = 0;
		else if (s->paused) *again = UR_REST_MS - (now - s->empty_since);
	} else {
		s->empty_since = 0;
	}
	if (s->host) {
		/* The port's own power is all the reading would say */
		if (in->computer || in->pin != 1) s->host = 0;
		s->can_ask = 0;
		s->since = 0;
		if (!s->host) s->granted = 0;
		return s->host ? UR_HOST : UR_DEVICE;
	}
	/* Only what is true now: power in, a detection or a failed reading
	 * (unsure is powered), and a computer seen during this plug */
	cond = in->pin == 1 && in->vbus == 0 && !in->charger && !s->computer;
	if (cond && now - s->start < UR_GRACE_MS) {
		*again = UR_GRACE_MS - (now - s->start);
		cond = 0;
	}
	s->can_ask = cond;
	if (!cond) {
		s->granted = 0;
		s->since = 0;
		return UR_DEVICE;
	}
	if (!s->since) s->since = nz(now);
	if (s->granted && s->granted == s->plug) {
		s->host = 1;
		return UR_HOST;
	}
	/* Power Automatically: once the plug has waited its settle, unless a
	 * computer paused it; then the plug is asked about */
	if (s->auto_mode && !s->paused) {
		if (now - s->since >= UR_SETTLE_MS) {
			s->granted = s->plug;
			s->host = 1;
			return UR_HOST;
		}
		*again = UR_SETTLE_MS - (now - s->since);
	}
	return UR_DEVICE;
}

const char *ur_fixed_role(const char *text)
{
	for (const char *l = text; l && *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL) {
		if (!strncmp(l, "ROLE=host", 9) && (!l[9] || l[9] == '\n'))
			return "host";
		if (!strncmp(l, "ROLE=device", 11) && (!l[11] || l[11] == '\n'))
			return "device";
		if (!strncmp(l, "ROLE=demand", 11) && (!l[11] || l[11] == '\n'))
			return "demand";
	}
	return NULL;
}

int ur_demand_parse(const char *text, int *on)
{
	size_t n;

	if (!text || !on)
		return 0;
	n = strlen(text);
	while (n && (text[n - 1] == '\n' || text[n - 1] == '\r'))
		n--;
	if ((n == 2 && !strncmp(text, "on", 2)) || (n == 1 && text[0] == '1')) {
		*on = 1;
		return 1;
	}
	if ((n == 3 && !strncmp(text, "off", 3)) || (n == 1 && text[0] == '0')) {
		*on = 0;
		return 1;
	}
	return 0;
}

int ur_demand_low(const ur_demand *d, int bat_mv)
{
	return d->bat_min && bat_mv < d->bat_min + (d->wanted ? 0 : UR_BAT_STEP_MV);
}

int ur_demand_tell(const ur_demand *d, const char *want, int bat_mv, int own5v)
{
	if (!d->bat_min || !strcmp(want, "host"))
		return UR_TELL_ROLE;
	if (own5v == 1)
		return UR_TELL_NOTHING;
	return own5v == 0 && ur_demand_low(d, bat_mv) ? UR_TELL_LOW : UR_TELL_ROLE;
}

int ur_demand_set(ur_demand *d, int on, int vbus, int dev_held, int bat_mv)
{
	if (!d)
		return 0;
	if (!on) {
		d->wanted = 0;
		d->seen_dev = 0;
		d->looking = 0;
		return 1;
	}
	if (vbus != 0 || dev_held || ur_demand_low(d, bat_mv))
		return 0;
	d->wanted = 1;
	d->seen_dev = 0;
	d->looking = 0;
	d->computer = 0;
	return 1;
}

const char *ur_demand_want(ur_demand *d, const ur_demand_in *in, const char **why)
{
	const char *w, *want, *idle = d->idle ? d->idle : "none";

	(void)in->udc_state;
	if (in->vbus > 0) {
		d->wanted = 0;
		d->seen_dev = 0;
		want = "device";
		w = "power coming in on the port: a device until it goes";
	} else if (in->vbus < 0) {
		d->wanted = 0;
		d->seen_dev = 0;
		want = "device";
		w = "power reading failed: a device until it can be read";
	} else if (in->dev_held) {
		d->wanted = 0;
		d->seen_dev = 0;
		want = "device";
		w = "the launcher holds the port for a computer";
	} else if (in->computer) {
		d->wanted = 0;
		d->seen_dev = 0;
		d->computer = 1;
		want = idle;
		w = "a computer on the host bus: back to device";
	} else if (d->wanted && ur_demand_low(d, in->bat_mv)) {
		d->wanted = 0;
		d->seen_dev = 0;
		want = idle;
		w = in->bat_mv < 0 ? "the battery cannot be read: back to rest"
		                   : "the battery is too low for the port's 5 V: back to rest";
	} else if (d->wanted) {
		if (in->role_now && !strncmp(in->role_now, "host", 4)) {
			if (in->accessory) {
				d->seen_dev = 1;
				d->looking = 0;
			}
			if (d->looking && in->bus_any)
				d->look_until = in->now + UR_LOOK_MS;
			if (d->looking && !in->bus_any && (int)(in->now - d->look_until) >= 0) {
				d->wanted = 0;
				want = idle;
				w = "no accessory on the port at the start: at rest";
			} else if (d->seen_dev && !in->bus_any) {
				d->wanted = 0;
				d->seen_dev = 0;
				want = idle;
				w = "accessory unplugged: back to rest";
			} else {
				want = "host";
				w = "host mode active for USB accessory";
			}
		} else if (in->link_busy) {
			want = "device";
			w = "waiting for gadget link to unbind before host";
		} else {
			want = "host";
			w = "host mode requested for USB accessory";
		}
	} else if (in->link_busy) {
		want = "device";
		w = "waiting for gadget link to unbind after unplug";
	} else {
		want = idle;
		w = "at rest (no external power, no host demand)";
	}
	if (!d->wanted)
		d->looking = 0;
	if (why)
		*why = w;
	return want;
}

int ur_demand_start(ur_demand *d, int vbus, int accessory, int computer, int bat_mv, unsigned now)
{
	if (vbus != 0 || computer || (!accessory && !d->look) || ur_demand_low(d, bat_mv))
		return 0;
	d->wanted = 1;
	d->seen_dev = accessory;
	d->looking = !accessory;
	d->look_until = now + UR_LOOK_MS;
	d->computer = 0;
	return 1;
}

/* The keys whose values move without a fact changing */
static int moving(const char *key, unsigned long len)
{
	static const char *const part[] = {
		"_NOW", "_AVG", "CAPACITY", "TEMP", "CHARGE_COUNTER", "CHARGE_FULL", "CHARGE_EMPTY",
		"ENERGY", "TIME_TO", "CYCLE_COUNT", "_MAX", "_MIN",
	};
	char k[64];

	if (len >= sizeof k) return 0;
	memcpy(k, key, len);
	k[len] = '\0';
	for (unsigned i = 0; i < sizeof part / sizeof part[0]; i++)
		if (strstr(k, part[i])) return 1;
	return 0;
}

void ur_uevent_line(const char *uevent, char *out, unsigned long n)
{
	unsigned long used = 0;

	if (!n) return;
	out[0] = '\0';
	for (const char *l = uevent; l && *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL) {
		const char *end = strchr(l, '\n'), *eq;
		unsigned long len = end ? (unsigned long)(end - l) : strlen(l);

		if (!len) continue;
		if (!strncmp(l, "POWER_SUPPLY_", 13)) { l += 13; len -= 13; }
		eq = memchr(l, '=', len);
		if (!eq || moving(l, (unsigned long)(eq - l))) continue;
		if (used && used + 1 < n) out[used++] = ' ';
		for (unsigned long i = 0; i < len && used + 1 < n; i++) out[used++] = l[i];
		out[used] = '\0';
	}
}

const char *ur_vbus_words(long uv)
{
	if (uv < 0) return "-";
	if (uv < 500000) return "0 V";
	if (uv < 4000000) return "some, under 4 V";
	return "5 V";
}

int ur_power_read(const unsigned char vcal[4], const unsigned char bat[4], const unsigned char rails[4],
                  ur_power *out)
{
	int c0 = vcal[0] << 8 | vcal[1], c1 = vcal[2] << 8 | vcal[3], k, b, usb;

	if (c1 <= c0) return 0;
	k = (4025 - 2300) * 1000 / (c1 - c0);
	b = 4025 - k * c1 / 1000;
	out->bat_mv = (k * (bat[0] << 8 | bat[1])) / 1000 + b;
	out->bat_ma = (short)(bat[2] << 8 | bat[3]) * 172 / 1000;
	usb = rails[0] << 8 | rails[1];
	out->port_mv = usb > 1 ? (k * usb / 1000 + b) * 60 / 46 : 0;
	out->sys_mv = (k * (rails[2] << 8 | rails[3]) / 1000 + b) * 60 / 46;
	out->cpu_c = -1;
	out->low = out->limit = out->plug = 0;
	return 1;
}

void ur_power_flags(unsigned char status, unsigned char sts0, unsigned char sts1, ur_power *out)
{
	out->plug = status >> 6 & 1;
	out->low = sts0 >> 7 & 1;
	out->limit = sts1 >> 7 & 1;
}

int ur_bat_rest(const ur_power *p)
{
	if (p->bat_mv < 2500 || p->bat_mv > 5000)
		return -1;
	return p->bat_mv - p->bat_ma * UR_BAT_MOHM / 1000;
}

static int moved(int a, int b, int by)
{
	return a - b >= by || b - a >= by;
}

int ur_power_due(const ur_power *last, const ur_power *now, int host_last, int host, unsigned ms)
{
	if (!last || host_last != host) return 1;
	if (last->low != now->low || last->limit != now->limit || last->plug != now->plug) return 1;
	if (!host) return ms >= 60000;
	return ms >= 10000 || moved(last->bat_mv, now->bat_mv, 20) || moved(last->bat_ma, now->bat_ma, 100) ||
	       moved(last->sys_mv, now->sys_mv, 100) || moved(last->port_mv, now->port_mv, 100);
}

void ur_power_line(const ur_power *p, int host, char *out, unsigned long n)
{
	snprintf(out, n, "usbrole: power: battery %d mV %d mA, system %d mV, port %d mV, CPU %d C, %s%s%s%s\n", p->bat_mv,
	         p->bat_ma, p->sys_mv, p->port_mv, p->cpu_c, host ? "host" : "device", p->plug ? ", a cable's power seen" : "",
	         p->low ? ", system low once" : "", p->limit ? ", discharge limit once" : "");
}

/* A register's value from the regdump, 0 when it is not there */
static int reg_in(const char *dump, const char *name, unsigned long *v)
{
	size_t len = strlen(name);

	for (const char *l = dump; l && *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL) {
		const char *p = l;

		while (*p == ' ' || *p == '\t') p++;
		if (strncmp(p, name, len) || (p[len] != ' ' && p[len] != '=' && p[len] != '\t')) continue;
		p += len;
		while (*p == ' ' || *p == '\t' || *p == '=') p++;
		*v = strtoul(p, NULL, 16);
		return 1;
	}
	return 0;
}

void ur_dwc2_line(const char *dump, char *out, unsigned long n)
{
	static const char *const speed[4] = { "high", "full", "low", "full (48 MHz)" };
	unsigned long v;
	unsigned long used = 0;
	int k;

	if (!n) return;
	out[0] = '\0';
#define PUT(...) do { \
	k = snprintf(out + used, n - used, "%s", used ? "; " : ""); \
	if (k > 0 && (unsigned long)k < n - used) used += (unsigned long)k; \
	k = snprintf(out + used, n - used, __VA_ARGS__); \
	if (k > 0) used = (unsigned long)k < n - used ? used + (unsigned long)k : n - 1; \
} while (0)
	if (dump && reg_in(dump, "GINTSTS", &v))
		PUT("%s mode", v & 1 ? "host" : "device");
	if (dump && reg_in(dump, "GOTGCTL", &v))
		PUT("B session %lu%s, A session %lu, ID %s",
		    (v >> 19) & 1, (v & (1ul << 6)) ? ((v & (1ul << 7)) ? " (the driver's override, 1)"
		                                                     : " (the driver's override, 0)") : "",
		    (v >> 18) & 1, (v >> 16) & 1 ? "B" : "A");
	if (dump && reg_in(dump, "GUSBCFG", &v))
		PUT("forced %s", (v >> 30) & 1 ? "device" : (v >> 29) & 1 ? "host" : "nothing");
	if (dump && reg_in(dump, "DCTL", &v))
		PUT("pull-up %s", (v >> 1) & 1 ? "off" : "on");
	if (dump && reg_in(dump, "DSTS", &v))
		PUT("device side suspended %lu, speed %s", v & 1, speed[(v >> 1) & 3]);
	if (dump && reg_in(dump, "HPRT0", &v)) {
		static const char *const port_speed[4] = { "high", "full", "low", "-" };
		char more[64] = "";

		/* With a device on the port: whether the port is suspended (no
		 * start-of-frames then, and so no high-speed disconnect for the
		 * PHY to see: it samples the end of each one) and the speed the
		 * device took. An over-current whenever it is flagged. */
		if (v & 1)
			snprintf(more, sizeof more, ", suspended %lu, speed %s", (v >> 7) & 1,
			         port_speed[(v >> 17) & 3]);
		PUT("host port power %lu, connected %lu, enabled %lu%s%s", (v >> 12) & 1, v & 1,
		    (v >> 2) & 1, more, (v >> 4) & 1 ? ", over-current" : "");
	}
#undef PUT
	if (!used) snprintf(out, n, "-");
}

void ur_dwc2_lines(const char *dump, char *out, unsigned long n)
{
	unsigned long v, used = 0;
	int k;

	if (!n) return;
	out[0] = '\0';
	if (dump && reg_in(dump, "DSTS", &v)) {
		k = snprintf(out, n, "device side D+ %lu D- %lu", (v >> 22) & 1, (v >> 23) & 1);
		if (k > 0) used = (unsigned long)k < n ? (unsigned long)k : n - 1;
	}
	if (dump && reg_in(dump, "HPRT0", &v) && used + 1 < n) {
		k = snprintf(out + used, n - used, "%shost port D+ %lu D- %lu", used ? "; " : "",
		             (v >> 10) & 1, (v >> 11) & 1);
		if (k > 0) used = (unsigned long)k < n - used ? used + (unsigned long)k : n - 1;
	}
	/* The host's frame timer, read twice a few register reads apart: its
	 * time left in the frame (bits 31:16, in PHY clocks) moves while the
	 * port sends start-of-frames, and stands while it sends none */
	{
		unsigned long a, b;

		if (dump && reg_in(dump, "HFNUM", &a) && reg_in(dump, "HFNUM2", &b) && used + 1 < n)
			snprintf(out + used, n - used, "%sframe timer %s", used ? ", " : "",
			         a != b ? "running" : "standing");
	}
	if (!out[0]) snprintf(out, n, "-");
}

const char *ur_facts_head(int said, const char *facts, const char *last)
{
	if (!said) return "usbrole: the port's facts, at the start:\n";
	if (!facts || !last || strcmp(facts, last)) return "usbrole: the port's facts changed:\n";
	return NULL;
}

static int udc_session(const char *state)
{
	return state && (!strncmp(state, "configured", 10) || !strncmp(state, "addressed", 9) ||
	                 !strncmp(state, "default", 7));
}

static const char *fixed_want(const char *fixed, int asked, int vbus_sensed, int vbus,
                              const char *role_now, const char *udc_state, const char **why)
{
	const char *w;
	const char *want;

	if (!fixed || strcmp(fixed, "host")) {
		want = "device";
		w = "a device for good";
	} else if (vbus_sensed && vbus == 0 && role_now &&
	           (!strncmp(role_now, "device", 6) || !strncmp(role_now, "none", 4)) &&
	           udc_session(udc_state)) {
		want = "none";
		w = "cable unplugged with a session on the gadget: dropping B-session";
	} else if (asked) {
		want = "device";
		w = "the launcher holds the port for a computer";
	} else if (vbus_sensed && vbus > 0) {
		want = "device";
		w = "power coming in on the port: a device until it goes";
	} else if (vbus_sensed && vbus < 0) {
		want = "device";
		w = "power reading failed: a device until it can be read";
	} else if (role_now && !strncmp(role_now, "device", 6) && udc_session(udc_state)) {
		want = "device";
		w = "let go, and a computer's session still on the cable: a device until it ends";
	} else {
		want = "host";
		w = "a host for good, nothing holding the port";
	}
	if (why) *why = w;
	return want;
}

const char *ur_fixed_vbus_want(const char *fixed, int asked, int vbus, const char *role_now,
                               const char *udc_state, const char **why)
{
	return fixed_want(fixed, asked, 1, vbus, role_now, udc_state, why);
}

const char *ur_fixed_want(const char *fixed, int asked, const char *role_now,
                          const char *udc_state, const char **why)
{
	return fixed_want(fixed, asked, 0, 0, role_now, udc_state, why);
}

static size_t trim_len(const char *s)
{
	size_t n = s ? strlen(s) : 0;

	while (n && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ' || s[n - 1] == '\t'))
		n--;
	return n;
}

int ur_is_computer(const char *vendor, const char *product)
{
	size_t vn = trim_len(vendor), pn = trim_len(product);

	if (vn != 4 || strncmp(vendor, "05ac", 4))
		return 0;
	return (pn >= 3 && !strncmp(product, "Mac", 3)) ||
	       (pn >= 4 && !strncmp(product, "iMac", 4));
}

long ur_request_pid(const char *text)
{
	char *end;
	long pid;

	if (!text) return 0;
	pid = strtol(text, &end, 10);
	if (end == text || pid <= 0 || (*end && *end != '\n')) return 0;
	return pid;
}

int ur_request_held(const char *text)
{
	long pid = ur_request_pid(text);

	return pid > 0 && (kill((pid_t)pid, 0) == 0 || errno == EPERM);
}

int ur_default(const char *text, const char *key, char *out, unsigned long n)
{
	size_t len = strlen(key);

	if (!n) return 0;
	out[0] = '\0';
	for (const char *l = text; l && *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL) {
		const char *v, *end;
		unsigned long k = 0;

		if (strncmp(l, key, len) || l[len] != '=') continue;
		v = l + len + 1;
		end = strchr(v, '\n');
		if (!end) end = v + strlen(v);
		if (end > v && (*v == '"' || *v == '\'')) {
			char q = *v++;

			if (end > v && end[-1] == q) end--;
		}
		while (v < end && k + 1 < n) out[k++] = *v++;
		out[k] = '\0';
		return k > 0;
	}
	return 0;
}

void ur_regulator_line(const char *state, const char *microvolts, const char *users,
                       char *out, unsigned long n)
{
	int k;

	if (!n) return;
	k = snprintf(out, n, "%s%s%s%s%s%s%s",
	             state ? state : "",
	             state && (microvolts || users) ? ", " : "",
	             microvolts ? microvolts : "", microvolts ? " uV" : "",
	             microvolts && users ? ", " : "",
	             users ? users : "",
	             users ? (strcmp(users, "1") ? " users" : " user") : "");
	if (k <= 0 || !out[0]) snprintf(out, n, "-");
}

void ur_usb2phy_lines(long status, char *out, unsigned long n)
{
	if (!n) return;
	if (status >= 0)
		snprintf(out, n, "D+ %ld D- %ld (status 0x%08lx)", (status >> 4) & 1, (status >> 5) & 1,
		         (unsigned long)status);
	else
		snprintf(out, n, "status unread");
}

void ur_usb2phy_line(long status, long control, char *out, unsigned long n)
{
	unsigned long used = 0;
	int k;

	if (!n) return;
	out[0] = '\0';
	if (status >= 0)
		k = snprintf(out, n, "ID %s, B-valid %ld, A-valid %ld, host disconnect %ld",
		             (status >> 6) & 1 ? "high (B)" : "grounded (A)", (status >> 9) & 1,
		             (status >> 10) & 1, (status >> 7) & 1);
	else
		k = snprintf(out, n, "status unread");
	if (k > 0) used = (unsigned long)k < n ? (unsigned long)k : n - 1;
	if (used + 1 >= n) return;
	if (control < 0)
		snprintf(out + used, n - used, "; control unread");
	else if (!(control & 0xffff))
		snprintf(out + used, n - used, "; control 0x0000 (the controller's own)");
	else if ((control & 0xffff) == 0x1d1)
		snprintf(out + used, n - used, "; control 0x01d1 (suspended by the PHY's driver)");
	else
		snprintf(out + used, n - used, "; control 0x%04lx", (unsigned long)control & 0xffff);
}

int ur_fed_power(ur_fed *f, int vbus, int data)
{
	int now;

	if (vbus < 0)
		return 0;
	now = vbus == 1 && data;
	if (vbus == 0)
		f->capped = 0;
	if (now == f->data_was)
		return 0;
	f->data_was = now;
	return now;
}

int ur_fed_cap(ur_fed *f, int vbus, int configuration)
{
	if (vbus != 1 || configuration != UR_FED_CONFIG || f->capped)
		return 0;
	f->capped = 1;
	return 1;
}

int ur_module_alias(const char *alias)
{
	return !strncmp(alias, "usb:", 4) || !strncmp(alias, "sdio:", 5);
}

const char *ur_fed_word(int told, int data, int configuration)
{
	if (!told)
		return "-";
	if (!data)
		return "no";
	if (configuration <= 0)
		return "wait";
	return configuration == UR_FED_CONFIG ? "handheld" : "computer";
}

void ur_otg_sense(const char *scope, int online, ur_sense *in)
{
	int sink = scope && !strcmp(scope, "System");      /* a sink on CC: wants power */
	int source = scope && !strcmp(scope, "Device");    /* a source on CC: power coming */

	in->pin = scope ? sink : -1;
	in->vbus = source || online == 1 ? 1 : online == 0 ? 0 : -1;
}

const char *ur_otg_role(const char *otg_role)
{
	if (otg_role && !strcmp(otg_role, "usb_host"))
		return "host";
	if (otg_role && !strcmp(otg_role, "usb_device"))
		return "device";
	return "none";
}

const char *ur_otg_write(const char *otg_role, const char *want)
{
	const char *now = ur_otg_role(otg_role);

	if (!want)
		return NULL;
	if (!strcmp(want, "host"))
		return strcmp(now, "host") ? "usb_host" : NULL;
	/* a device: only out of host; "none" is the manager's own start's */
	return !strcmp(now, "host") ? "usb_device" : NULL;
}

int ur_switch_event(const char *msg, unsigned long len, char *name, unsigned long name_n,
                    char *id, unsigned long id_n)
{
	const char *end = msg + len, *last, *product = NULL;
	int usb = 0, device = 0;
	unsigned long vendor, prod, k;
	char *stop;

	if (!name_n || !id_n || len < 6 || strncmp(msg, "bind@", 5) || !memchr(msg, '\0', len))
		return 0;
	last = strrchr(msg, '/');
	if (!last || !last[1])
		return 0;
	for (const char *f = msg + strlen(msg) + 1; f < end; f += strnlen(f, (size_t)(end - f)) + 1) {
		if (!memchr(f, '\0', (size_t)(end - f)))
			break;
		if (!strcmp(f, "SUBSYSTEM=usb"))
			usb = 1;
		else if (!strcmp(f, "DEVTYPE=usb_device"))
			device = 1;
		else if (!strncmp(f, "PRODUCT=", 8))
			product = f + 8;
	}
	if (!usb || !device || !product)
		return 0;
	vendor = strtoul(product, &stop, 16);
	if (stop == product || *stop != '/' || vendor > 0xffff)
		return 0;
	product = stop + 1;
	prod = strtoul(product, &stop, 16);
	if (stop == product || *stop != '/' || prod > 0xffff)
		return 0;
	k = strlen(last + 1);
	if (k + 1 > name_n || (unsigned long)snprintf(id, id_n, "%04lx:%04lx", vendor, prod) + 1 > id_n)
		return 0;
	memcpy(name, last + 1, k + 1);
	return 1;
}

int ur_switch_config(const char *const *dirs, const char *id)
{
	size_t len = strlen(id);

	if (!len)
		return 0;
	for (; *dirs; dirs++) {
		DIR *d = opendir(*dirs);
		struct dirent *e;
		int found = 0;

		if (!d)
			continue;
		while (!found && (e = readdir(d)))
			found = !strncmp(e->d_name, id, len);
		closedir(d);
		if (found)
			return 1;
	}
	return 0;
}
