/*
 * Minimal time-based debouncer, same style as btn_fsm.h: no globals, no OS,
 * the caller owns time (monotonic int64 ms) and timers.
 *
 * Feed every raw level change (GPIO interrupt, or periodic samples) with
 * debounce_input(). A level is accepted once the raw input has not changed
 * for settle_ms; then cb(ctx, level, at_ms) is called with
 * at_ms = time of the last raw change + settle_ms (the moment it became
 * stable, independent of how late debounce_timeout() runs). A raw glitch
 * that returns to the accepted level before settling produces nothing.
 * Repeated identical samples do not restart the settle timer.
 *
 * Driving both modules from one delayable work item: on expiry call
 * debounce_timeout() first and pass each reported edge to btn_fsm_input()
 * with its at_ms, then call btn_fsm_timeout(now), then reschedule for
 * min(debounce_next_deadline(), btn_fsm_next_deadline()).
 */
#ifndef DEBOUNCE_H_
#define DEBOUNCE_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef BTN_NO_DEADLINE
#define BTN_NO_DEADLINE INT64_MAX
#endif

#define DEBOUNCE_DEFAULT_SETTLE_MS 20

/* Treat as opaque. */
struct debounce {
	int64_t deadline; /* BTN_NO_DEADLINE if no change pending */
	uint32_t settle_ms;
	bool stable;      /* accepted (debounced) level */
	bool raw;         /* last raw level seen */
};

typedef void (*debounce_cb)(void *ctx, bool level, int64_t at_ms);

/** settle_ms 0 -> default. initial: accepted level at start (no callback). */
void debounce_init(struct debounce *d, uint32_t settle_ms, bool initial);

/** Feed a raw level sample/edge. May report one edge whose deadline passed. */
void debounce_input(struct debounce *d, bool raw, int64_t now_ms,
		    debounce_cb cb, void *ctx);

/** Call once now_ms >= debounce_next_deadline(); early/late is harmless. */
void debounce_timeout(struct debounce *d, int64_t now_ms, debounce_cb cb,
		      void *ctx);

/** Absolute time of the next needed timeout call, or BTN_NO_DEADLINE. */
int64_t debounce_next_deadline(const struct debounce *d);

/** Accepted (debounced) level. */
bool debounce_level(const struct debounce *d);

#ifdef __cplusplus
}
#endif

#endif /* DEBOUNCE_H_ */
