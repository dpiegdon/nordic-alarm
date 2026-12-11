/*
 * Button gesture state machine for a Matter Generic Switch endpoint
 * (Switch cluster 0x003B, features MS | MSR | MSL | MSM, *not* AS,
 * NumberOfPositions = 2, cluster revision 2 rules).
 *
 * Pure and deterministic: no globals, no allocation, no OS. The caller owns
 * time (monotonic int64 milliseconds, e.g. k_uptime_get()) and feeds
 * debounced edges plus timer expiries; events come back through a callback,
 * synchronously, in the order they must be logged.
 *
 * Event positions: InitialPress/LongPress/MultiPressOngoing carry
 * NewPosition = 1, ShortRelease/LongRelease/MultiPressComplete carry
 * PreviousPosition = 1 (BTN_FSM_PRESSED_POSITION). CurrentPosition attribute
 * = btn_fsm_is_pressed() ? 1 : 0 (update it before forwarding the events of
 * the same call).
 *
 * Terms: T_long = long_press_ms, T_win = multi_press_window_ms, M =
 * multi_press_max. A deadline is "reached" when now >= deadline (inclusive),
 * so a press held exactly T_long is long, and a press exactly T_win after
 * the previous release starts a new sequence.
 *
 * Emitted sequences (IP = InitialPress, LP = LongPress, SR = ShortRelease,
 * LR = LongRelease, MPO(n) = MultiPressOngoing, MPC(n) = MultiPressComplete):
 *
 *   gesture                              events
 *   -----------------------------------  ---------------------------------------
 *   single click                         IP, SR, (T_win later) MPC(1)
 *   double click                         IP, SR, IP, MPO(2), SR, MPC(2)
 *   triple click (M >= 3)                IP, SR, IP, MPO(2), SR, IP, MPO(3), SR,
 *                                        MPC(3)
 *   n > M clicks                         IP, SR, ..., IP, MPO(M), SR  (presses
 *                                        1..M as usual), then presses M+1..n
 *                                        produce NOTHING, then MPC(0) once the
 *                                        switch stayed released for T_win
 *   long press (1st press held >=T_long) IP, (at T_long) LP, (release) LR.
 *                                        No MPO/MPC; the next press starts a
 *                                        new sequence immediately (no window).
 *   click, then 2nd press held long      IP, SR, IP, MPO(2), (no LP), SR, MPC(2)
 *   long press, then click               IP, LP, LR, IP, SR, MPC(1)
 *
 * Rules and sources (connectedhomeip @1206d45d, checked out at
 * modules/lib/matter, and the Matter 1.5.1 Application Cluster spec text
 * § 1.13 "Switch Cluster" as quoted verbatim in the matter.js generated
 * types @matter/types 0.17.0 src/clusters/switch.d.ts):
 *  - InitialPress on every counted press (spec § 1.13.6.2; test plan
 *    src/python_testing/TC_SWTCH.py TC-SWTCH-2.5 steps 5a/6b: IP precedes
 *    MPO(n) for each 2nd+ press, then SR).
 *  - MultiPressOngoing(n) for presses n = 2..M, emitted at press time right
 *    after IP (spec § 1.13.6.6.2 "a value of 2 when the second press ... has
 *    been detected"; data_model/1.4/clusters/Switch.xml constrains
 *    CurrentNumberOfPressesCounted to 2..MultiPressMax).
 *  - More than M presses (spec § 1.13.5.3, MultiPressMax, cluster rev >= 2):
 *    "shall generate a MultiPressComplete event with the
 *    TotalNumberOfPressesCounted field set to zero (indicating an aborted
 *    sequence), and shall NOT generate any further InitialPress and
 *    MultiPressOngoing events until the switch has become fully idle".
 *    Implemented like matter.js SwitchServer.ts: presses beyond M are
 *    swallowed (no IP/MPO, and no SR since no IP was reported for them),
 *    each release restarts the window, MPC(0) when the window expires.
 *    The timing of MPC(0) (at sequence end, not at the (M+1)th press) is an
 *    interpretation; MPC is defined as sent "after it has been detected that
 *    the sequence has ended" (§ 1.13.6.7) and TC-SWTCH-2.6 step 6b expects
 *    it after the operator stops.
 *  - Long presses (spec § 1.13.6.3, MSM without AS): LongPress "shall NOT be
 *    generated during a multi-press sequence", "shall only be generated
 *    after the first InitialPress following a MultiPressComplete", "shall
 *    NOT be generated after a MultiPressOngoing event without an intervening
 *    MultiPressComplete"; a cycle is either (IP, LP, LR) or a multi-press
 *    cycle ending in MPC "where presses that would otherwise be reported as
 *    long presses are instead reported as a counted press". Hence a long
 *    2nd+ press is a normal counted press ending in SR (also TC-SWTCH-2.5
 *    step 8a), and a long 1st press has no MPC (TC-SWTCH-2.5 step 9a).
 *  - LongRelease iff LongPress was generated since the IP, else ShortRelease
 *    (§ 1.13.6.4, § 1.13.6.5).
 *
 * Robustness: repeated identical edges are ignored; btn_fsm_input() first
 * processes a deadline that has already been reached (so late timer
 * callbacks cannot reorder events); btn_fsm_timeout() before the deadline is
 * a no-op; a timestamp smaller than one already seen is treated as the
 * latest seen timestamp.
 */
#ifndef BTN_FSM_H_
#define BTN_FSM_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Returned by *_next_deadline() when no timeout call is needed. */
#define BTN_NO_DEADLINE INT64_MAX

/** Switch position while pressed (NewPosition / PreviousPosition). */
#define BTN_FSM_PRESSED_POSITION 1

#define BTN_FSM_DEFAULT_LONG_PRESS_MS 1000
#define BTN_FSM_DEFAULT_MULTI_PRESS_WINDOW_MS 400
#define BTN_FSM_DEFAULT_MULTI_PRESS_MAX 3

struct btn_fsm_config {
	uint32_t long_press_ms;         /* 0 -> default */
	uint32_t multi_press_window_ms; /* 0 -> default */
	uint8_t multi_press_max;        /* 0 -> default, 1 -> 2 (spec min) */
};

/* Treat as opaque. */
struct btn_fsm {
	struct btn_fsm_config cfg;
	int64_t deadline; /* BTN_NO_DEADLINE if none */
	int64_t last_now;
	uint8_t count;    /* presses counted in this sequence, 0 = idle */
	bool pressed;
	bool long_press;  /* LongPress emitted for the current press */
	bool aborted;     /* more than multi_press_max presses */
};

enum btn_event_type {
	BTN_EV_INITIAL_PRESS,
	BTN_EV_LONG_PRESS,
	BTN_EV_SHORT_RELEASE,
	BTN_EV_LONG_RELEASE,
	BTN_EV_MULTI_PRESS_ONGOING,  /* count = CurrentNumberOfPressesCounted */
	BTN_EV_MULTI_PRESS_COMPLETE, /* count = TotalNumberOfPressesCounted */
};

struct btn_event {
	enum btn_event_type type;
	uint8_t count; /* multi-press events only, else 0 */
};

typedef void (*btn_event_cb)(void *ctx, const struct btn_event *ev);

/** cfg may be NULL for defaults. Starts released and idle. */
void btn_fsm_init(struct btn_fsm *f, const struct btn_fsm_config *cfg);

/** Feed a debounced level. Emits 0..n events through cb (cb may be NULL). */
void btn_fsm_input(struct btn_fsm *f, bool pressed, int64_t now_ms,
		   btn_event_cb cb, void *ctx);

/** Call once now_ms >= btn_fsm_next_deadline(); early/late/spurious is ok. */
void btn_fsm_timeout(struct btn_fsm *f, int64_t now_ms, btn_event_cb cb,
		     void *ctx);

/** Absolute time of the next needed timeout call, or BTN_NO_DEADLINE. */
int64_t btn_fsm_next_deadline(const struct btn_fsm *f);

/** Debounced level; CurrentPosition = pressed ? 1 : 0. */
bool btn_fsm_is_pressed(const struct btn_fsm *f);

#ifdef __cplusplus
}
#endif

#endif /* BTN_FSM_H_ */
