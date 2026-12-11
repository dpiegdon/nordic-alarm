/*
 * Host tests for src/buttons (btn_fsm + debounce).
 *
 * Scenario scripts are whitespace separated ops, times relative to a base:
 *   P<t>  press edge        R<t>  release edge       T<t>  btn_fsm_timeout
 *   A<t>  ideal timer: call timeout at each deadline <= t
 *   =<t>  assert next deadline == base + t      =-  assert no deadline
 *   ?1/?0 assert pressed / released             |   append "|" to the log
 * Events are logged as IP LP SR LR MPO<n> MPC<n>.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "btn_fsm.h"
#include "debounce.h"

static int failures;
static int checks;

#define CHECK(cond, ...)                                                       \
	do {                                                                   \
		checks++;                                                      \
		if (!(cond)) {                                                 \
			failures++;                                            \
			printf("FAIL %s:%d: ", __FILE__, __LINE__);            \
			printf(__VA_ARGS__);                                   \
			printf("\n");                                          \
		}                                                              \
	} while (0)

struct log {
	char buf[1024];
};

static void log_append(struct log *l, const char *s)
{
	size_t n = strlen(l->buf);

	snprintf(l->buf + n, sizeof(l->buf) - n, "%s%s", n ? " " : "", s);
}

static void log_cb(void *ctx, const struct btn_event *ev)
{
	char tmp[16];

	switch (ev->type) {
	case BTN_EV_INITIAL_PRESS: strcpy(tmp, "IP"); break;
	case BTN_EV_LONG_PRESS: strcpy(tmp, "LP"); break;
	case BTN_EV_SHORT_RELEASE: strcpy(tmp, "SR"); break;
	case BTN_EV_LONG_RELEASE: strcpy(tmp, "LR"); break;
	case BTN_EV_MULTI_PRESS_ONGOING:
		snprintf(tmp, sizeof(tmp), "MPO%u", ev->count);
		break;
	case BTN_EV_MULTI_PRESS_COMPLETE:
		snprintf(tmp, sizeof(tmp), "MPC%u", ev->count);
		break;
	default: strcpy(tmp, "??"); break;
	}
	log_append(ctx, tmp);
}

static bool run_script(const char *name, const struct btn_fsm_config *cfg,
		       int64_t base, const char *script, const char *expect)
{
	struct btn_fsm f;
	struct log l = { "" };
	const char *p = script;
	bool ok = true;

	btn_fsm_init(&f, cfg);
	while (*p) {
		char op;
		char *end;
		int64_t t = 0;

		while (*p == ' ') {
			p++;
		}
		if (!*p) {
			break;
		}
		op = *p++;
		if (op == '=' && *p == '-') {
			p++;
			if (btn_fsm_next_deadline(&f) != BTN_NO_DEADLINE) {
				printf("  [%s] deadline set, expected none\n", name);
				ok = false;
			}
			continue;
		}
		if (op != '|') {
			t = strtoll(p, &end, 10);
			p = end;
		}
		switch (op) {
		case 'P': btn_fsm_input(&f, true, base + t, log_cb, &l); break;
		case 'R': btn_fsm_input(&f, false, base + t, log_cb, &l); break;
		case 'T': btn_fsm_timeout(&f, base + t, log_cb, &l); break;
		case 'A':
			for (int guard = 0;
			     btn_fsm_next_deadline(&f) <= base + t; guard++) {
				if (guard == 100) {
					printf("  [%s] deadline not consumed\n",
					       name);
					return false;
				}
				btn_fsm_timeout(&f, btn_fsm_next_deadline(&f),
						log_cb, &l);
			}
			break;
		case '=':
			if (btn_fsm_next_deadline(&f) != base + t) {
				printf("  [%s] deadline %lld, expected %lld\n",
				       name,
				       (long long)(btn_fsm_next_deadline(&f) - base),
				       (long long)t);
				ok = false;
			}
			break;
		case '?':
			if (btn_fsm_is_pressed(&f) != (t != 0)) {
				printf("  [%s] pressed state mismatch\n", name);
				ok = false;
			}
			break;
		case '|': log_append(&l, "|"); break;
		default:
			printf("  [%s] bad script op '%c'\n", name, op);
			return false;
		}
	}
	if (strcmp(l.buf, expect) != 0) {
		printf("  [%s]\n    got:    %s\n    expect: %s\n", name, l.buf,
		       expect);
		ok = false;
	}
	return ok;
}

struct scenario {
	const char *name;
	const char *script;
	const char *expect;
};

/* default-like config used by the table: long 1000, window 400, max 3 */
static const struct scenario scenarios[] = {
	{ "single click", "P0 ?1 R100 ?0 =500 A10000 =-", "IP SR MPC1" },
	{ "double click", "P0 R100 P300 =- R400 A10000",
	  "IP SR IP MPO2 SR MPC2" },
	{ "triple click", "P0 R100 P300 R400 P600 R700 A10000",
	  "IP SR IP MPO2 SR IP MPO3 SR MPC3" },
	{ "4 clicks > max 3 -> aborted",
	  "P0 R100 P300 R400 P600 R700 P900 | R1000 | P1200 R1300 | A10000",
	  "IP SR IP MPO2 SR IP MPO3 SR | | | MPC0" },
	{ "aborted: each release restarts window",
	  "P0 R50 P100 R150 P200 R250 P300 R350 =750 T749 | P700 R800 =1200 "
	  "T1199 | T1200",
	  "IP SR IP MPO2 SR IP MPO3 SR | | MPC0" },
	{ "aborted then new sequence after window",
	  "P0 R50 P100 R150 P200 R250 P300 R350 P1000 R1100 A9000",
	  "IP SR IP MPO2 SR IP MPO3 SR MPC0 IP SR MPC1" },
	{ "long press", "P0 =1000 T999 | T1000 | ?1 =- R3000 =- A99999",
	  "IP | LP | LR" },
	{ "long press: release 1ms before threshold", "P0 R999 A99999",
	  "IP SR MPC1" },
	{ "long press: release exactly at threshold, no timeout call",
	  "P0 R1000 =- A99999", "IP LP LR" },
	{ "long press: late timeout, then release", "P0 T5000 R5001",
	  "IP LP LR" },
	{ "long press then click: new sequence immediately",
	  "P0 A2000 R2000 P2010 R2050 A9999", "IP LP LR IP SR MPC1" },
	{ "click then long 2nd press: no LP",
	  "P0 R100 P300 =- T5000 T99999 | R99999 A999999",
	  "IP SR IP MPO2 | SR MPC2" },
	{ "click then long 3rd press",
	  "P0 R100 P200 R300 P400 T9000 R9000 A99999",
	  "IP SR IP MPO2 SR IP MPO3 SR MPC3" },
	{ "window boundary: press 1ms before expiry continues",
	  "P0 R100 P499 R550 A9999", "IP SR IP MPO2 SR MPC2" },
	{ "window boundary: press exactly at expiry starts new seq",
	  "P0 R100 P500 R550 A9999", "IP SR MPC1 IP SR MPC1" },
	{ "late window timeout processed by press input",
	  "P0 R100 P3000 | R3100 A9999", "IP SR MPC1 IP | SR MPC1" },
	{ "timeout calls early/spurious are harmless",
	  "T-5 T0 P0 T1 T500 R600 T600 T999 | T1000 | T1000 T1100",
	  "IP SR | MPC1 |" },
	{ "duplicate edges ignored",
	  "R0 P10 P20 P30 R110 R120 P200 P210 R300 R301 A9999",
	  "IP SR IP MPO2 SR MPC2" },
	{ "duplicate press does not restart long timer",
	  "P0 P900 =1000 T1000 R1200", "IP LP LR" },
	{ "time going backwards treated as last time",
	  "P100 R50 =500 A9999", "IP SR MPC1" },
};

static void test_scenarios(void)
{
	static const int64_t bases[] = {
		0, 123456789, -5000000000LL, INT64_MAX / 2,
		INT64_MAX - 2000000, INT64_MIN + 1000,
	};
	const struct btn_fsm_config cfg = { 1000, 400, 3 };

	for (size_t b = 0; b < sizeof(bases) / sizeof(bases[0]); b++) {
		for (size_t i = 0; i < sizeof(scenarios) / sizeof(scenarios[0]);
		     i++) {
			const struct scenario *s = &scenarios[i];

			CHECK(run_script(s->name, &cfg, bases[b], s->script,
					 s->expect),
			      "scenario '%s' base %lld", s->name,
			      (long long)bases[b]);
		}
	}
}

static void test_configs(void)
{
	const struct btn_fsm_config max2 = { 500, 300, 2 };
	const struct btn_fsm_config max1 = { 500, 300, 1 };
	const struct btn_fsm_config max5 = { 500, 300, 5 };
	struct btn_fsm f;

	CHECK(run_script("max2 double", &max2, 0, "P0 R10 P20 R30 A9999",
			 "IP SR IP MPO2 SR MPC2"), "max2 double");
	CHECK(run_script("max2 triple", &max2, 0,
			 "P0 R10 P20 R30 P40 R50 A9999",
			 "IP SR IP MPO2 SR MPC0"), "max2 triple");
	CHECK(run_script("max1 clamped to 2", &max1, 0,
			 "P0 R10 P20 R30 P40 R50 A9999",
			 "IP SR IP MPO2 SR MPC0"), "max1");
	CHECK(run_script("max5 x5", &max5, 0,
			 "P0 R10 P20 R30 P40 R50 P60 R70 P80 R90 A9999",
			 "IP SR IP MPO2 SR IP MPO3 SR IP MPO4 SR IP MPO5 SR MPC5"),
	      "max5");
	CHECK(run_script("NULL config defaults", NULL, 0,
			 "P0 =1000 R10 =410 P20 R30 P40 R50 P60 R70 A9999",
			 "IP SR IP MPO2 SR IP MPO3 SR MPC0"), "defaults");

	/* NULL callback must be safe and still advance state */
	btn_fsm_init(&f, NULL);
	btn_fsm_input(&f, true, 0, NULL, NULL);
	btn_fsm_timeout(&f, 5000, NULL, NULL);
	btn_fsm_input(&f, false, 6000, NULL, NULL);
	CHECK(btn_fsm_next_deadline(&f) == BTN_NO_DEADLINE, "NULL cb");
}

static void test_two_instances(void)
{
	const struct btn_fsm_config ca = { 1000, 400, 3 };
	const struct btn_fsm_config cb = { 200, 100, 2 };
	struct btn_fsm a, b;
	struct log la = { "" }, lb = { "" };

	btn_fsm_init(&a, &ca);
	btn_fsm_init(&b, &cb);
	btn_fsm_input(&a, true, 0, log_cb, &la);
	btn_fsm_input(&b, true, 0, log_cb, &lb);
	btn_fsm_input(&b, false, 50, log_cb, &lb);
	btn_fsm_timeout(&a, 150, log_cb, &la);
	btn_fsm_timeout(&b, 150, log_cb, &lb);
	btn_fsm_timeout(&a, 1000, log_cb, &la);
	btn_fsm_timeout(&b, 1000, log_cb, &lb);
	btn_fsm_input(&a, false, 1100, log_cb, &la);
	CHECK(strcmp(la.buf, "IP LP LR") == 0, "instance a: %s", la.buf);
	CHECK(strcmp(lb.buf, "IP SR MPC1") == 0, "instance b: %s", lb.buf);
}

/* ---- debouncer ---- */

struct edge_log {
	int n;
	bool level[32];
	int64_t at[32];
};

static void edge_cb(void *ctx, bool level, int64_t at_ms)
{
	struct edge_log *e = ctx;

	if (e->n < 32) {
		e->level[e->n] = level;
		e->at[e->n] = at_ms;
	}
	e->n++;
}

static void test_debounce(void)
{
	struct debounce d;
	struct edge_log e = { 0 };
	const int64_t base = INT64_MAX / 4;

	debounce_init(&d, 0, false);
	CHECK(d.settle_ms == DEBOUNCE_DEFAULT_SETTLE_MS, "default settle");
	CHECK(debounce_next_deadline(&d) == BTN_NO_DEADLINE, "idle");

	/* bounce on press: 0 1 0 1 0 1 within a few ms, then stable */
	debounce_input(&d, true, base + 0, edge_cb, &e);
	debounce_input(&d, false, base + 2, edge_cb, &e);
	CHECK(debounce_next_deadline(&d) == BTN_NO_DEADLINE, "glitch cancel");
	debounce_input(&d, true, base + 3, edge_cb, &e);
	debounce_input(&d, false, base + 5, edge_cb, &e);
	debounce_input(&d, true, base + 7, edge_cb, &e);
	debounce_input(&d, true, base + 15, edge_cb, &e); /* same level */
	CHECK(debounce_next_deadline(&d) == base + 27, "deadline %lld",
	      (long long)(debounce_next_deadline(&d) - base));
	debounce_timeout(&d, base + 26, edge_cb, &e);
	CHECK(e.n == 0, "early timeout");
	debounce_timeout(&d, base + 40, edge_cb, &e); /* late */
	CHECK(e.n == 1 && e.level[0] && e.at[0] == base + 27, "press edge");
	CHECK(debounce_level(&d), "level pressed");
	debounce_timeout(&d, base + 50, edge_cb, &e);
	CHECK(e.n == 1, "spurious timeout");

	/* release whose timeout is never called: next input commits it */
	debounce_input(&d, false, base + 100, edge_cb, &e);
	debounce_input(&d, true, base + 500, edge_cb, &e);
	CHECK(e.n == 2 && !e.level[1] && e.at[1] == base + 120,
	      "late commit by input");
	CHECK(debounce_next_deadline(&d) == base + 520, "new pending");
	debounce_input(&d, false, base + 505, edge_cb, &e);
	CHECK(debounce_next_deadline(&d) == BTN_NO_DEADLINE && e.n == 2,
	      "glitch after release");
}

/* bouncy raw input -> debouncer -> fsm, driven like a single work item */
struct chain {
	struct debounce d;
	struct btn_fsm f;
	struct log l;
};

static void chain_edge(void *ctx, bool level, int64_t at_ms)
{
	struct chain *c = ctx;

	btn_fsm_input(&c->f, level, at_ms, log_cb, &c->l);
}

static void chain_raw(struct chain *c, bool raw, int64_t now)
{
	debounce_input(&c->d, raw, now, chain_edge, c);
}

static void chain_until(struct chain *c, int64_t until)
{
	for (int guard = 0; guard < 100; guard++) {
		int64_t dd = debounce_next_deadline(&c->d);
		int64_t fd = btn_fsm_next_deadline(&c->f);
		int64_t t = dd < fd ? dd : fd;

		if (t > until) {
			return;
		}
		debounce_timeout(&c->d, t, chain_edge, c);
		btn_fsm_timeout(&c->f, t, log_cb, &c->l);
	}
}

static void bouncy(struct chain *c, bool level, int64_t t)
{
	/* 4 bounces of 1..3 ms before the final level */
	chain_raw(c, level, t);
	chain_raw(c, !level, t + 1);
	chain_raw(c, level, t + 2);
	chain_raw(c, !level, t + 5);
	chain_raw(c, level, t + 6);
}

static void test_bounce_chain(void)
{
	const struct btn_fsm_config cfg = { 1000, 400, 3 };
	struct chain c = { .l = { "" } };
	int64_t t = -1000000;

	debounce_init(&c.d, 20, false);
	btn_fsm_init(&c.f, &cfg);
	/* double click with bouncy contacts */
	bouncy(&c, true, t);
	chain_until(&c, t + 100);
	bouncy(&c, false, t + 100);
	chain_until(&c, t + 250);
	bouncy(&c, true, t + 250);
	chain_until(&c, t + 400);
	bouncy(&c, false, t + 400);
	chain_until(&c, t + 5000);
	/* long press, bouncy */
	bouncy(&c, true, t + 6000);
	chain_until(&c, t + 8000);
	bouncy(&c, false, t + 8000);
	chain_until(&c, t + 20000);
	CHECK(strcmp(c.l.buf, "IP SR IP MPO2 SR MPC2 IP LP LR") == 0,
	      "bounce chain: %s", c.l.buf);
}

/* ---- randomized invariant checker ---- */

struct checker {
	struct btn_fsm_config cfg;
	int64_t now;          /* time of the current call */
	bool call_is_press;   /* current call is a real press edge */
	bool call_is_release; /* current call is a real release edge */
	bool pressed;         /* physical (debounced) state before the call */
	bool in_seq;
	bool ip_open;         /* IP reported, release event pending */
	bool long_press;
	uint8_t ips;          /* IPs in this sequence */
	unsigned presses;     /* physical presses in this sequence */
	int64_t press_t;      /* time of first press of the sequence */
	int64_t release_t;    /* time of the last release */
	enum btn_event_type last_type;
	int events_in_call;
	bool ip_in_call;
	bool mpc_in_call;
	unsigned long n_mpc[8];
	unsigned long n_lp;
	bool failed;
};

#define INV(c, cond, msg)                                                      \
	do {                                                                   \
		checks++;                                                      \
		if (!(cond) && !(c)->failed) {                                 \
			failures++;                                            \
			(c)->failed = true;                                    \
			printf("FAIL invariant: %s (t=%lld)\n", msg,           \
			       (long long)(c)->now);                           \
		}                                                              \
	} while (0)

static void check_cb(void *ctx, const struct btn_event *ev)
{
	struct checker *c = ctx;
	uint8_t max = c->cfg.multi_press_max;

	c->events_in_call++;
	switch (ev->type) {
	case BTN_EV_INITIAL_PRESS:
		INV(c, c->call_is_press, "IP without press edge");
		INV(c, !c->ip_open, "IP while previous press open");
		INV(c, !c->ip_in_call, "two IPs in one call");
		if (!c->in_seq) {
			c->in_seq = true;
			c->ips = 0;
			c->presses = 0;
			c->press_t = c->now;
		}
		c->ips++;
		c->ip_open = true;
		c->ip_in_call = true;
		break;
	case BTN_EV_MULTI_PRESS_ONGOING:
		INV(c, c->last_type == BTN_EV_INITIAL_PRESS && c->ip_in_call,
		    "MPO not right after IP");
		INV(c, ev->count == c->ips && ev->count >= 2 &&
			       ev->count <= max, "MPO count");
		break;
	case BTN_EV_LONG_PRESS:
		INV(c, c->pressed, "LP while released");
		INV(c, c->in_seq && c->ips == 1 && c->presses == 1,
		    "LP not on first press");
		INV(c, !c->long_press, "second LP");
		INV(c, c->now - c->press_t >= c->cfg.long_press_ms,
		    "LP too early");
		c->long_press = true;
		c->n_lp++;
		break;
	case BTN_EV_SHORT_RELEASE:
		INV(c, c->call_is_release, "SR without release edge");
		INV(c, c->ip_open && !c->long_press, "SR without open IP");
		INV(c, c->now - c->press_t < c->cfg.long_press_ms ||
			       c->presses > 1, "SR for long first press");
		c->ip_open = false;
		break;
	case BTN_EV_LONG_RELEASE:
		INV(c, c->call_is_release, "LR without release edge");
		INV(c, c->ip_open && c->long_press, "LR without LP");
		c->ip_open = false;
		c->in_seq = false;
		c->long_press = false;
		break;
	case BTN_EV_MULTI_PRESS_COMPLETE:
		INV(c, c->in_seq && !c->long_press && !c->ip_open,
		    "MPC outside multi-press sequence");
		INV(c, !c->pressed || c->call_is_press, "MPC while pressed");
		INV(c, c->now - c->release_t >= c->cfg.multi_press_window_ms,
		    "MPC before window expired");
		if (c->presses > max) {
			INV(c, ev->count == 0, "MPC over max must be 0");
		} else {
			INV(c, ev->count == c->presses && c->ips == c->presses,
			    "MPC count");
		}
		c->n_mpc[ev->count < 8 ? ev->count : 7]++;
		c->in_seq = false;
		c->mpc_in_call = true;
		break;
	}
	c->last_type = ev->type;
}

static void check_call(struct checker *c, struct btn_fsm *f, int kind,
		       bool level, int64_t now)
{
	bool was_in_seq = c->in_seq;
	int64_t gap = now - c->release_t;

	c->now = now;
	c->events_in_call = 0;
	c->ip_in_call = false;
	c->mpc_in_call = false;
	c->call_is_press = kind == 0 && level && !c->pressed;
	c->call_is_release = kind == 0 && !level && c->pressed;

	if (kind == 0) {
		btn_fsm_input(f, level, now, check_cb, c);
	} else {
		bool early = now < btn_fsm_next_deadline(f);

		btn_fsm_timeout(f, now, check_cb, c);
		INV(c, !early || c->events_in_call == 0, "event before deadline");
	}
	if (kind == 0 && level == c->pressed) {
		INV(c, c->events_in_call <= 1, "duplicate edge emitted events");
	}
	if (c->call_is_press) {
		/* a press within the window continues the sequence */
		if (was_in_seq && !c->long_press && gap <
		    (int64_t)c->cfg.multi_press_window_ms) {
			INV(c, !c->mpc_in_call, "sequence ended inside window");
		}
		if (!c->ip_in_call) {
			INV(c, c->in_seq && c->presses >=
				       c->cfg.multi_press_max,
			    "press swallowed below max");
		}
		c->presses++;
		c->pressed = true;
	}
	if (c->call_is_release) {
		c->release_t = now;
		c->pressed = false;
	}
	INV(c, btn_fsm_is_pressed(f) == c->pressed, "is_pressed mismatch");
	INV(c, btn_fsm_next_deadline(f) >= now ||
		       btn_fsm_next_deadline(f) == BTN_NO_DEADLINE,
	    "deadline in the past after call");
}

static uint64_t rng_state = 0x9E3779B97F4A7C15ULL;

static uint32_t rnd(uint32_t n)
{
	rng_state ^= rng_state << 13;
	rng_state ^= rng_state >> 7;
	rng_state ^= rng_state << 17;
	return (uint32_t)(rng_state % n);
}

static void test_random(void)
{
	unsigned long total_mpc[8] = { 0 };
	unsigned long total_lp = 0;

	for (int run = 0; run < 2000; run++) {
		struct checker c = { 0 };
		struct btn_fsm f;
		int64_t now = (int64_t)rnd(1000000) * 1000000 - 400000000000LL;
		bool level = false;

		c.cfg.long_press_ms = 200 + rnd(1000);
		c.cfg.multi_press_window_ms = 50 + rnd(500);
		c.cfg.multi_press_max = (uint8_t)(2 + rnd(4));
		btn_fsm_init(&f, &c.cfg);
		c.release_t = INT64_MIN / 2;

		for (int step = 0; step < 400 && !c.failed; step++) {
			uint32_t r = rnd(100);

			if (r < 55) {
				/* scale gaps around the configured times */
				uint32_t span = rnd(3) == 0 ?
					c.cfg.long_press_ms * 2 :
					c.cfg.multi_press_window_ms * 2;
				now += rnd(span + 1);
				if (rnd(10) != 0) {
					level = !level;
				}
				check_call(&c, &f, 0, level, now);
			} else if (r < 85) {
				/* ideal timer at the deadline, if any */
				int64_t d = btn_fsm_next_deadline(&f);

				if (d != BTN_NO_DEADLINE && d - now < 100000) {
					now = d + (rnd(4) == 0 ? rnd(300) : 0);
					check_call(&c, &f, 1, false, now);
				}
			} else {
				/* spurious/early timeout */
				now += rnd(50);
				check_call(&c, &f, 1, false, now);
			}
		}
		/* every sequence must end */
		now += 1;
		check_call(&c, &f, 0, false, now);
		check_call(&c, &f, 1, false, now + 100000);
		INV(&c, !c.in_seq && !c.ip_open, "sequence never ended");
		INV(&c, btn_fsm_next_deadline(&f) == BTN_NO_DEADLINE,
		    "deadline left at idle");
		for (int i = 0; i < 8; i++) {
			total_mpc[i] += c.n_mpc[i];
		}
		total_lp += c.n_lp;
		if (c.failed) {
			printf("  random run %d failed (cfg %u/%u/%u)\n", run,
			       c.cfg.long_press_ms, c.cfg.multi_press_window_ms,
			       c.cfg.multi_press_max);
			break;
		}
	}
	printf("random: MPC0=%lu MPC1=%lu MPC2=%lu MPC3=%lu MPC4=%lu "
	       "MPC5=%lu LP=%lu\n", total_mpc[0], total_mpc[1], total_mpc[2],
	       total_mpc[3], total_mpc[4], total_mpc[5], total_lp);
	/* make sure the stress actually covers every path */
	CHECK(total_mpc[0] > 0 && total_mpc[1] > 0 && total_mpc[2] > 0 &&
		      total_mpc[3] > 0 && total_lp > 0, "random coverage");
}

int main(void)
{
	test_scenarios();
	test_configs();
	test_two_instances();
	test_debounce();
	test_bounce_chain();
	test_random();
	printf("%s: %d checks, %d failures\n", failures ? "FAILED" : "OK",
	       checks, failures);
	return failures ? 1 : 0;
}
