/*
 * Minimal time-based debouncer, see debounce.h.
 */
#include "debounce.h"

#include <stddef.h>

void debounce_init(struct debounce *d, uint32_t settle_ms, bool initial)
{
	d->settle_ms = settle_ms != 0 ? settle_ms : DEBOUNCE_DEFAULT_SETTLE_MS;
	d->stable = initial;
	d->raw = initial;
	d->deadline = BTN_NO_DEADLINE;
}

void debounce_timeout(struct debounce *d, int64_t now_ms, debounce_cb cb,
		      void *ctx)
{
	int64_t at = d->deadline;

	if (at == BTN_NO_DEADLINE || now_ms < at) {
		return;
	}
	d->deadline = BTN_NO_DEADLINE;
	if (d->raw != d->stable) {
		d->stable = d->raw;
		if (cb != NULL) {
			cb(ctx, d->stable, at);
		}
	}
}

void debounce_input(struct debounce *d, bool raw, int64_t now_ms,
		    debounce_cb cb, void *ctx)
{
	debounce_timeout(d, now_ms, cb, ctx);
	if (raw == d->raw) {
		return;
	}
	d->raw = raw;
	if (raw == d->stable) {
		/* glitch ended before settling */
		d->deadline = BTN_NO_DEADLINE;
	} else if (now_ms > INT64_MAX - 1 - (int64_t)d->settle_ms) {
		d->deadline = INT64_MAX - 1;
	} else {
		d->deadline = now_ms + (int64_t)d->settle_ms;
	}
}

int64_t debounce_next_deadline(const struct debounce *d)
{
	return d->deadline;
}

bool debounce_level(const struct debounce *d)
{
	return d->stable;
}
