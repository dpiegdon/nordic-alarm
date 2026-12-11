/*
 * Button gesture state machine, see btn_fsm.h for the rules and sources.
 */
#include "btn_fsm.h"

#include <stddef.h>

static int64_t add_ms(int64_t t, uint32_t ms)
{
	/* saturate below BTN_NO_DEADLINE so a deadline never means "none" */
	if (t > INT64_MAX - 1 - (int64_t)ms) {
		return INT64_MAX - 1;
	}
	return t + (int64_t)ms;
}

static void emit(btn_event_cb cb, void *ctx, enum btn_event_type type,
		 uint8_t count)
{
	struct btn_event ev = { .type = type, .count = count };

	if (cb != NULL) {
		cb(ctx, &ev);
	}
}

static int64_t clamp_now(struct btn_fsm *f, int64_t now_ms)
{
	if (now_ms < f->last_now) {
		return f->last_now;
	}
	f->last_now = now_ms;
	return now_ms;
}

static void end_sequence(struct btn_fsm *f)
{
	f->count = 0;
	f->aborted = false;
	f->long_press = false;
	f->deadline = BTN_NO_DEADLINE;
}

void btn_fsm_init(struct btn_fsm *f, const struct btn_fsm_config *cfg)
{
	f->cfg.long_press_ms = BTN_FSM_DEFAULT_LONG_PRESS_MS;
	f->cfg.multi_press_window_ms = BTN_FSM_DEFAULT_MULTI_PRESS_WINDOW_MS;
	f->cfg.multi_press_max = BTN_FSM_DEFAULT_MULTI_PRESS_MAX;
	if (cfg != NULL) {
		if (cfg->long_press_ms != 0) {
			f->cfg.long_press_ms = cfg->long_press_ms;
		}
		if (cfg->multi_press_window_ms != 0) {
			f->cfg.multi_press_window_ms = cfg->multi_press_window_ms;
		}
		if (cfg->multi_press_max == 1) {
			f->cfg.multi_press_max = 2;
		} else if (cfg->multi_press_max != 0) {
			f->cfg.multi_press_max = cfg->multi_press_max;
		}
	}
	f->pressed = false;
	f->last_now = INT64_MIN;
	end_sequence(f);
}

static void handle_deadline(struct btn_fsm *f, int64_t now, btn_event_cb cb,
			    void *ctx)
{
	if (f->deadline == BTN_NO_DEADLINE || now < f->deadline) {
		return;
	}
	f->deadline = BTN_NO_DEADLINE;

	if (f->pressed) {
		/* long-press timer, only armed for the 1st press */
		f->long_press = true;
		emit(cb, ctx, BTN_EV_LONG_PRESS, 0);
	} else {
		/* multi-press window expired: sequence over */
		emit(cb, ctx, BTN_EV_MULTI_PRESS_COMPLETE,
		     f->aborted ? 0 : f->count);
		end_sequence(f);
	}
}

static void handle_press(struct btn_fsm *f, int64_t now, btn_event_cb cb,
			 void *ctx)
{
	if (f->count == 0) {
		/* first press of a new sequence */
		f->count = 1;
		f->deadline = add_ms(now, f->cfg.long_press_ms);
		emit(cb, ctx, BTN_EV_INITIAL_PRESS, 0);
		return;
	}

	/* 2nd+ press inside the window: counted, never long */
	f->deadline = BTN_NO_DEADLINE;
	if (f->aborted) {
		return;
	}
	if (f->count >= f->cfg.multi_press_max) {
		f->aborted = true;
		return;
	}
	f->count++;
	emit(cb, ctx, BTN_EV_INITIAL_PRESS, 0);
	emit(cb, ctx, BTN_EV_MULTI_PRESS_ONGOING, f->count);
}

static void handle_release(struct btn_fsm *f, int64_t now, btn_event_cb cb,
			   void *ctx)
{
	if (f->long_press) {
		emit(cb, ctx, BTN_EV_LONG_RELEASE, 0);
		end_sequence(f);
		return;
	}
	if (!f->aborted) {
		emit(cb, ctx, BTN_EV_SHORT_RELEASE, 0);
	}
	f->deadline = add_ms(now, f->cfg.multi_press_window_ms);
}

void btn_fsm_input(struct btn_fsm *f, bool pressed, int64_t now_ms,
		   btn_event_cb cb, void *ctx)
{
	int64_t now = clamp_now(f, now_ms);

	handle_deadline(f, now, cb, ctx);
	if (pressed == f->pressed) {
		return;
	}
	f->pressed = pressed;
	if (pressed) {
		handle_press(f, now, cb, ctx);
	} else {
		handle_release(f, now, cb, ctx);
	}
}

void btn_fsm_timeout(struct btn_fsm *f, int64_t now_ms, btn_event_cb cb,
		     void *ctx)
{
	handle_deadline(f, clamp_now(f, now_ms), cb, ctx);
}

int64_t btn_fsm_next_deadline(const struct btn_fsm *f)
{
	return f->deadline;
}

bool btn_fsm_is_pressed(const struct btn_fsm *f)
{
	return f->pressed;
}
