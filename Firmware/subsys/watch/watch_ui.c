/*
 * Copyright (c) 2026 PenEngineering S.R.L
 * SPDX-License-Identifier: Apache-2.0
 *
 * Binary Watch — user interface state machine. See watch_ui.h.
 */

#include <watch/watch_ui.h>

#define FRAME_NONE 0xFFFFu

static bool is_set_mode(enum watch_mode mode)
{
	return mode == WATCH_MODE_SET_HOUR || mode == WATCH_MODE_SET_MINUTE;
}

static void draw(struct watch_ui *ui, uint8_t hour, uint8_t minute)
{
	uint16_t frame = (uint16_t)(((hour & WATCH_HOUR_MASK) << 8) | (minute & WATCH_MINUTE_MASK));

	if (frame != ui->frame) {
		ui->frame = frame;
		ui->ops->display(ui->ctx, hour & WATCH_HOUR_MASK, minute & WATCH_MINUTE_MASK);
	}
}

static uint8_t shown_hour(const struct watch_ui_cfg *cfg, uint8_t hour)
{
	if (!cfg->hour12) {
		return hour;
	}
	hour %= 12;
	return hour == 0 ? 12 : hour;
}

static int64_t ms_to_next_second(const struct watch_time *t)
{
	return 1000 - (t->ms % 1000);
}

/* Draws the current mode. SHOW and SECONDS also schedule their next clock read. */
static void render(struct watch_ui *ui, int64_t now)
{
	struct watch_time t;

	switch (ui->mode) {
	case WATCH_MODE_SHOW:
	case WATCH_MODE_SECONDS:
		if (ui->ops->get_time(ui->ctx, &t) < 0) {
			draw(ui, 0, 0);
			ui->redraw_at = WATCH_NEVER;
			return;
		}
		if (ui->mode == WATCH_MODE_SHOW) {
			uint8_t sec = t.sec > 59 ? 59 : t.sec;

			draw(ui, shown_hour(ui->cfg, t.hour), t.min);
			/*
			 * Next minute boundary. The uptime clock (HSI) does not run in
			 * step with the RTC, but the clock is re-read then: an early
			 * wake-up just schedules the remaining few milliseconds.
			 */
			ui->redraw_at = now + ms_to_next_second(&t) + (int64_t)(59 - sec) * 1000;
		} else {
			draw(ui, 0, t.sec);
			ui->redraw_at = now + ms_to_next_second(&t);
		}
		return;
	case WATCH_MODE_SET_HOUR:
		draw(ui, ui->edit.hour, ui->blink_on ? WATCH_MINUTE_MASK : 0);
		return;
	case WATCH_MODE_SET_MINUTE:
		draw(ui, ui->blink_on ? WATCH_HOUR_MASK : 0, ui->edit.min);
		return;
	case WATCH_MODE_SLEEP:
	default:
		draw(ui, 0, 0);
		return;
	}
}

static void enter(struct watch_ui *ui, enum watch_mode mode, int64_t now)
{
	ui->mode = mode;

	switch (mode) {
	case WATCH_MODE_SHOW:
		ui->mode_until = now + ui->cfg->show_ms;
		break;
	case WATCH_MODE_SECONDS:
		ui->mode_until = now + ui->cfg->seconds_ms;
		break;
	case WATCH_MODE_SET_HOUR:
	case WATCH_MODE_SET_MINUTE:
		ui->mode_until = now + ui->cfg->set_timeout_ms;
		ui->blink_on = true;
		ui->redraw_at = now + ui->cfg->blink_ms;
		break;
	case WATCH_MODE_SLEEP:
	default:
		ui->mode = WATCH_MODE_SLEEP;
		ui->mode_until = WATCH_NEVER;
		ui->redraw_at = WATCH_NEVER;
		ui->long_armed = false;
		break;
	}

	render(ui, now);
}

static void start_set(struct watch_ui *ui, int64_t now)
{
	if (ui->ops->get_time(ui->ctx, &ui->edit) < 0) {
		ui->edit = (struct watch_time){0};
	}
	ui->long_armed = false;
	enter(ui, WATCH_MODE_SET_HOUR, now);
}

static void commit(struct watch_ui *ui, int64_t now)
{
	const struct watch_time t = {
		.hour = ui->edit.hour,
		.min = ui->edit.min,
		.sec = 0,
		.ms = 0,
	};

	/* On failure SHOW reads the clock back, so what is shown is the truth. */
	(void)ui->ops->set_time(ui->ctx, &t);
	ui->long_armed = false;
	enter(ui, WATCH_MODE_SHOW, now);
}

static void wake(struct watch_ui *ui, enum watch_key key, int64_t now)
{
	struct watch_time t;

	if (ui->ops->get_time(ui->ctx, &t) < 0) {
		watch_ui_prompt_set(ui, now); /* never set: nothing to show */
		return;
	}

	if (key == WATCH_KEY_MODE) {
		ui->long_armed = true;
		enter(ui, WATCH_MODE_SHOW, now);
	} else {
		enter(ui, ui->cfg->seconds_ms ? WATCH_MODE_SECONDS : WATCH_MODE_SHOW, now);
	}
}

void watch_ui_init(struct watch_ui *ui, const struct watch_ui_cfg *cfg,
		   const struct watch_ui_ops *ops, void *ctx, int64_t now)
{
	*ui = (struct watch_ui){
		.cfg = cfg,
		.ops = ops,
		.ctx = ctx,
		.frame = FRAME_NONE,
	};
	enter(ui, WATCH_MODE_SLEEP, now);
}

void watch_ui_prompt_set(struct watch_ui *ui, int64_t now)
{
	ui->edit = (struct watch_time){0};
	ui->long_armed = false;
	enter(ui, WATCH_MODE_SET_HOUR, now);
}

void watch_ui_key(struct watch_ui *ui, enum watch_key key, enum watch_key_evt evt, int64_t now)
{
	if (evt == WATCH_KEY_RELEASE) {
		return;
	}

	switch (ui->mode) {
	case WATCH_MODE_SLEEP:
		if (evt == WATCH_KEY_PRESS) {
			wake(ui, key, now);
		}
		break;

	case WATCH_MODE_SHOW:
	case WATCH_MODE_SECONDS:
		if (key == WATCH_KEY_MODE) {
			if (evt == WATCH_KEY_PRESS) {
				ui->long_armed = true;
				enter(ui, WATCH_MODE_SHOW, now);
			} else if (evt == WATCH_KEY_LONG && ui->long_armed) {
				start_set(ui, now);
			}
		} else if (evt == WATCH_KEY_PRESS) {
			/* SET toggles the seconds view; held SET does nothing here. */
			bool to_seconds = ui->mode == WATCH_MODE_SHOW && ui->cfg->seconds_ms;

			enter(ui, to_seconds ? WATCH_MODE_SECONDS : WATCH_MODE_SHOW, now);
		}
		break;

	case WATCH_MODE_SET_HOUR:
	case WATCH_MODE_SET_MINUTE:
		if (key == WATCH_KEY_MODE) {
			if (evt != WATCH_KEY_PRESS) {
				break; /* still holding MODE from "hold to set" */
			}
			if (ui->mode == WATCH_MODE_SET_HOUR) {
				enter(ui, WATCH_MODE_SET_MINUTE, now);
			} else {
				commit(ui, now);
			}
		} else {
			/* SET: press, then auto-repeat (LONG, REPEAT...) step the value. */
			if (ui->mode == WATCH_MODE_SET_HOUR) {
				ui->edit.hour = (uint8_t)((ui->edit.hour + 1) % 24);
			} else {
				ui->edit.min = (uint8_t)((ui->edit.min + 1) % 60);
			}
			ui->mode_until = now + ui->cfg->set_timeout_ms;
			render(ui, now);
		}
		break;
	}
}

void watch_ui_process(struct watch_ui *ui, int64_t now)
{
	if (ui->mode == WATCH_MODE_SLEEP) {
		return;
	}

	if (now >= ui->mode_until) {
		enter(ui, WATCH_MODE_SLEEP, now); /* set modes: edit discarded */
		return;
	}

	if (now >= ui->redraw_at) {
		if (is_set_mode(ui->mode)) {
			ui->blink_on = !ui->blink_on;
			ui->redraw_at = now + ui->cfg->blink_ms;
		}
		render(ui, now);
	}
}

int64_t watch_ui_deadline(const struct watch_ui *ui)
{
	if (ui->mode == WATCH_MODE_SLEEP) {
		return WATCH_NEVER;
	}
	return ui->redraw_at < ui->mode_until ? ui->redraw_at : ui->mode_until;
}
