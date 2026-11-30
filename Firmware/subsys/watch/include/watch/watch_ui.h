/*
 * Copyright (c) 2026 PenEngineering S.R.L
 * SPDX-License-Identifier: Apache-2.0
 *
 * Binary Watch — user interface state machine.
 *
 *   SLEEP ──MODE──▶ SHOW ──hold MODE──▶ SET_HOUR ──MODE──▶ SET_MINUTE ──MODE──▶ SHOW
 *     ▲               │ ▲                  SET: hour+1        SET: minute+1   (saved,
 *     │              SET│SET                                                  sec = 0)
 *     │               ▼ │
 *     └──timeout── SECONDS          set modes time out to SLEEP without saving
 *
 * In the set modes the row being edited shows its value steadily and the
 * other row blinks all-on as the marker: a value of 0 stays visible as
 * "marker lit, row dark" and the value is readable while auto-repeating.
 * All-on is never a valid value for the marker row (hours <= 23, minutes <= 59).
 *
 * No hardware access and no Zephyr dependency (runs under ztest on
 * native_sim): the clock and the LEDs are reached through watch_ui_ops.
 */

#ifndef WATCH_UI_H_
#define WATCH_UI_H_

#include <stdbool.h>
#include <stdint.h>

#include <watch/watch_keys.h>

#define WATCH_HOUR_MASK   0x1Fu /* 5 LEDs: 16 8 4 2 1 */
#define WATCH_MINUTE_MASK 0x3Fu /* 6 LEDs: 32 16 8 4 2 1 */

enum watch_mode {
	WATCH_MODE_SLEEP,
	WATCH_MODE_SHOW,       /* hours + minutes */
	WATCH_MODE_SECONDS,    /* seconds on the minute row, hour row dark */
	WATCH_MODE_SET_HOUR,
	WATCH_MODE_SET_MINUTE,
};

struct watch_time {
	uint8_t hour; /* 0..23 */
	uint8_t min;  /* 0..59 */
	uint8_t sec;  /* 0..59 */
	uint16_t ms;  /* 0..999; 0 if the clock has no sub-seconds */
};

struct watch_ui_cfg {
	uint32_t show_ms;        /* SHOW duration */
	uint32_t seconds_ms;     /* SECONDS duration; 0 disables the view */
	uint32_t set_timeout_ms; /* set modes: inactivity before giving up */
	uint32_t blink_ms;       /* set-mode marker half-period */
	bool hour12;             /* SHOW in 12 h (1..12); set modes stay 24 h */
};

struct watch_ui_ops {
	/** 0 and the time, or a negative errno (clock never set, error). */
	int (*get_time)(void *ctx, struct watch_time *t);
	int (*set_time)(void *ctx, const struct watch_time *t);
	/** Values, not LED indices: hour row shows @p hour in binary, etc. */
	void (*display)(void *ctx, uint8_t hour, uint8_t minute);
};

struct watch_ui {
	const struct watch_ui_cfg *cfg;
	const struct watch_ui_ops *ops;
	void *ctx;
	enum watch_mode mode;
	struct watch_time edit;
	int64_t mode_until; /* back to SLEEP */
	int64_t redraw_at;  /* clock refresh (SHOW/SECONDS) or blink (set modes) */
	bool blink_on;
	bool long_armed;    /* this MODE press may turn into "hold to set" */
	uint16_t frame;     /* last frame written: hour << 8 | minute */
};

/** Starts in SLEEP with the display off. */
void watch_ui_init(struct watch_ui *ui, const struct watch_ui_cfg *cfg,
		   const struct watch_ui_ops *ops, void *ctx, int64_t now);

/** Key event from watch_keys. */
void watch_ui_key(struct watch_ui *ui, enum watch_key key, enum watch_key_evt evt, int64_t now);

/** Runs timeouts and redraws due at @p now. */
void watch_ui_process(struct watch_ui *ui, int64_t now);

/** Earliest time watch_ui_process() has work, or WATCH_NEVER (SLEEP). */
int64_t watch_ui_deadline(const struct watch_ui *ui);

/** Enters SET_HOUR at 00:00 — used at boot when the clock was never set. */
void watch_ui_prompt_set(struct watch_ui *ui, int64_t now);

static inline enum watch_mode watch_ui_mode(const struct watch_ui *ui)
{
	return ui->mode;
}

#endif /* WATCH_UI_H_ */
