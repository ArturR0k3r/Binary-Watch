/*
 * Copyright (c) 2026 PenEngineering S.R.L
 * SPDX-License-Identifier: Apache-2.0
 *
 * watch_ui: modes, setting the time, timeouts, redraw scheduling — and one
 * end-to-end run from raw button edges through watch_keys.
 */

#include <errno.h>

#include <zephyr/ztest.h>

#include <watch/watch_keys.h>
#include <watch/watch_ui.h>

#define SHOW 3000
#define SECONDS 5000
#define SET_TIMEOUT 30000
#define BLINK 250

#define MS_PER_DAY (24LL * 3600 * 1000)
#define HMS(h, m, s) ((((h) * 60LL + (m)) * 60 + (s)) * 1000)

static struct watch_ui_cfg cfg;
static struct watch_ui ui;

/* Fake RTC: a time of day that advances with the test's clock. */
static int64_t g_now;
static bool clock_valid;
static int64_t clock_offset; /* time of day at g_now == 0, ms */
static int set_calls;
static struct watch_time last_set;

/* Fake LEDs */
static uint8_t shown_hour, shown_min;
static int display_writes;

static int fake_get_time(void *ctx, struct watch_time *t)
{
	ARG_UNUSED(ctx);
	if (!clock_valid) {
		return -ENODATA;
	}

	int64_t tod = ((clock_offset + g_now) % MS_PER_DAY + MS_PER_DAY) % MS_PER_DAY;

	t->hour = tod / 3600000;
	t->min = (tod / 60000) % 60;
	t->sec = (tod / 1000) % 60;
	t->ms = tod % 1000;
	return 0;
}

static int fake_set_time(void *ctx, const struct watch_time *t)
{
	ARG_UNUSED(ctx);
	set_calls++;
	last_set = *t;
	clock_valid = true;
	clock_offset = HMS(t->hour, t->min, t->sec) + t->ms - g_now;
	return 0;
}

static void fake_display(void *ctx, uint8_t hour, uint8_t minute)
{
	ARG_UNUSED(ctx);
	shown_hour = hour;
	shown_min = minute;
	display_writes++;
}

static const struct watch_ui_ops ops = {
	.get_time = fake_get_time,
	.set_time = fake_set_time,
	.display = fake_display,
};

static void set_clock(int64_t tod_ms)
{
	clock_valid = true;
	clock_offset = tod_ms - g_now;
}

static void key(enum watch_key k, enum watch_key_evt evt)
{
	watch_ui_key(&ui, k, evt, g_now);
}

static void press(enum watch_key k)
{
	key(k, WATCH_KEY_PRESS);
	key(k, WATCH_KEY_RELEASE);
}

/* Advance the test clock to @p t, running the UI at each deadline on the way. */
static void run_to(int64_t t)
{
	int64_t d;

	while ((d = watch_ui_deadline(&ui)) <= t) {
		g_now = d;
		watch_ui_process(&ui, g_now);
	}
	g_now = t;
}

#define assert_display(h, m)                                                                \
	do {                                                                                \
		zassert_equal(shown_hour, (h), "hour row %u, want %u", shown_hour, (h));    \
		zassert_equal(shown_min, (m), "minute row %u, want %u", shown_min, (m));    \
	} while (0)

#define assert_mode(m) zassert_equal(watch_ui_mode(&ui), (m), "mode %d, want %d", \
				     watch_ui_mode(&ui), (m))

static void before(void *f)
{
	ARG_UNUSED(f);
	cfg = (struct watch_ui_cfg){
		.show_ms = SHOW,
		.seconds_ms = SECONDS,
		.set_timeout_ms = SET_TIMEOUT,
		.blink_ms = BLINK,
		.hour12 = false,
	};
	g_now = 100000;
	clock_valid = false;
	clock_offset = 0;
	set_calls = 0;
	shown_hour = 0xAA;
	shown_min = 0xAA;
	display_writes = 0;
	watch_ui_init(&ui, &cfg, &ops, NULL, g_now);
}

ZTEST(watch_ui, test_starts_asleep_and_dark)
{
	assert_mode(WATCH_MODE_SLEEP);
	assert_display(0, 0);
	zassert_equal(watch_ui_deadline(&ui), WATCH_NEVER);
}

ZTEST(watch_ui, test_mode_shows_time_then_sleeps)
{
	set_clock(HMS(13, 37, 10));
	press(WATCH_KEY_MODE);
	assert_mode(WATCH_MODE_SHOW);
	assert_display(13, 37);

	int64_t start = g_now;

	run_to(start + SHOW - 1);
	assert_mode(WATCH_MODE_SHOW);
	run_to(start + SHOW);
	assert_mode(WATCH_MODE_SLEEP);
	assert_display(0, 0);
	zassert_equal(watch_ui_deadline(&ui), WATCH_NEVER);
}

ZTEST(watch_ui, test_mode_again_restarts_display_time)
{
	set_clock(HMS(9, 5, 0));
	press(WATCH_KEY_MODE);
	run_to(g_now + 2000);
	press(WATCH_KEY_MODE);

	int64_t again = g_now;

	run_to(again + SHOW - 1);
	assert_mode(WATCH_MODE_SHOW);
	run_to(again + SHOW);
	assert_mode(WATCH_MODE_SLEEP);
}

ZTEST(watch_ui, test_show_redraws_at_minute_rollover)
{
	set_clock(HMS(13, 37, 59) + 900);
	press(WATCH_KEY_MODE);
	assert_display(13, 37);
	zassert_equal(watch_ui_deadline(&ui), g_now + 100, "redraw at the minute boundary");

	run_to(g_now + 100);
	assert_display(13, 38);
}

ZTEST(watch_ui, test_12h_display)
{
	cfg.hour12 = true;

	set_clock(HMS(13, 37, 0));
	press(WATCH_KEY_MODE);
	assert_display(1, 37);
	run_to(g_now + SHOW);

	set_clock(HMS(0, 15, 0));
	press(WATCH_KEY_MODE);
	assert_display(12, 15);
	run_to(g_now + SHOW);

	set_clock(HMS(12, 0, 0));
	press(WATCH_KEY_MODE);
	assert_display(12, 0);
}

ZTEST(watch_ui, test_unset_clock_prompts_for_time)
{
	press(WATCH_KEY_MODE);
	assert_mode(WATCH_MODE_SET_HOUR);
	assert_display(0, WATCH_MINUTE_MASK); /* hour 0, marker row lit */

	run_to(g_now + BLINK);
	assert_display(0, 0); /* marker off */
	run_to(g_now + BLINK);
	assert_display(0, WATCH_MINUTE_MASK);
}

ZTEST(watch_ui, test_set_key_on_unset_clock_also_prompts)
{
	press(WATCH_KEY_SET);
	assert_mode(WATCH_MODE_SET_HOUR);
}

ZTEST(watch_ui, test_hold_mode_and_set_the_time)
{
	set_clock(HMS(13, 37, 42));
	key(WATCH_KEY_MODE, WATCH_KEY_PRESS);
	assert_mode(WATCH_MODE_SHOW);
	key(WATCH_KEY_MODE, WATCH_KEY_LONG);
	assert_mode(WATCH_MODE_SET_HOUR);
	assert_display(13, WATCH_MINUTE_MASK); /* starts from the current time */
	key(WATCH_KEY_MODE, WATCH_KEY_RELEASE);

	press(WATCH_KEY_SET);
	assert_display(14, WATCH_MINUTE_MASK);

	press(WATCH_KEY_MODE);
	assert_mode(WATCH_MODE_SET_MINUTE);
	assert_display(WATCH_HOUR_MASK, 37);

	press(WATCH_KEY_SET);
	press(WATCH_KEY_SET);
	press(WATCH_KEY_SET);
	assert_display(WATCH_HOUR_MASK, 40);
	zassert_equal(set_calls, 0, "nothing saved before the final MODE");

	press(WATCH_KEY_MODE);
	zassert_equal(set_calls, 1);
	zassert_equal(last_set.hour, 14);
	zassert_equal(last_set.min, 40);
	zassert_equal(last_set.sec, 0, "seconds restart at the commit press");
	assert_mode(WATCH_MODE_SHOW);
	assert_display(14, 40);
}

ZTEST(watch_ui, test_values_wrap)
{
	set_clock(HMS(23, 59, 0));
	key(WATCH_KEY_MODE, WATCH_KEY_PRESS);
	key(WATCH_KEY_MODE, WATCH_KEY_LONG);

	press(WATCH_KEY_SET);
	assert_display(0, WATCH_MINUTE_MASK);
	press(WATCH_KEY_MODE);
	press(WATCH_KEY_SET);
	assert_display(WATCH_HOUR_MASK, 0);
}

ZTEST(watch_ui, test_set_auto_repeat_steps_and_keeps_mode_alive)
{
	set_clock(HMS(8, 0, 0));
	key(WATCH_KEY_MODE, WATCH_KEY_PRESS);
	key(WATCH_KEY_MODE, WATCH_KEY_LONG);

	run_to(g_now + SET_TIMEOUT - 1000);
	key(WATCH_KEY_SET, WATCH_KEY_PRESS);
	key(WATCH_KEY_SET, WATCH_KEY_LONG);
	key(WATCH_KEY_SET, WATCH_KEY_REPEAT);
	key(WATCH_KEY_SET, WATCH_KEY_REPEAT);
	assert_display(12, ui.blink_on ? WATCH_MINUTE_MASK : 0);

	run_to(g_now + SET_TIMEOUT - 1);
	assert_mode(WATCH_MODE_SET_HOUR);
}

ZTEST(watch_ui, test_set_timeout_discards_edit)
{
	set_clock(HMS(10, 10, 0));
	key(WATCH_KEY_MODE, WATCH_KEY_PRESS);
	key(WATCH_KEY_MODE, WATCH_KEY_LONG);
	press(WATCH_KEY_SET);

	run_to(g_now + SET_TIMEOUT);
	assert_mode(WATCH_MODE_SLEEP);
	assert_display(0, 0);
	zassert_equal(set_calls, 0);
}

ZTEST(watch_ui, test_holding_the_commit_press_does_not_reenter_set)
{
	set_clock(HMS(6, 30, 0));
	key(WATCH_KEY_MODE, WATCH_KEY_PRESS);
	key(WATCH_KEY_MODE, WATCH_KEY_LONG);
	key(WATCH_KEY_MODE, WATCH_KEY_RELEASE);
	press(WATCH_KEY_MODE); /* -> minutes */

	key(WATCH_KEY_MODE, WATCH_KEY_PRESS); /* commit */
	assert_mode(WATCH_MODE_SHOW);
	key(WATCH_KEY_MODE, WATCH_KEY_LONG); /* ...held a little too long */
	assert_mode(WATCH_MODE_SHOW);
}

ZTEST(watch_ui, test_mode_long_inside_set_mode_is_ignored)
{
	set_clock(HMS(6, 30, 0));
	key(WATCH_KEY_MODE, WATCH_KEY_PRESS);
	key(WATCH_KEY_MODE, WATCH_KEY_LONG);
	key(WATCH_KEY_MODE, WATCH_KEY_REPEAT);
	assert_mode(WATCH_MODE_SET_HOUR);
}

ZTEST(watch_ui, test_seconds_view_toggle)
{
	set_clock(HMS(13, 37, 42) + 250);
	press(WATCH_KEY_MODE);
	press(WATCH_KEY_SET);
	assert_mode(WATCH_MODE_SECONDS);
	assert_display(0, 42);
	zassert_equal(watch_ui_deadline(&ui), g_now + 750, "redraw at the next second");

	run_to(g_now + 750);
	assert_display(0, 43);

	press(WATCH_KEY_SET);
	assert_mode(WATCH_MODE_SHOW);
	assert_display(13, 37);
}

ZTEST(watch_ui, test_seconds_view_times_out)
{
	set_clock(HMS(1, 2, 3));
	press(WATCH_KEY_SET); /* straight from sleep */
	assert_mode(WATCH_MODE_SECONDS);

	int64_t start = g_now;

	run_to(start + SECONDS - 1);
	assert_mode(WATCH_MODE_SECONDS);
	run_to(start + SECONDS);
	assert_mode(WATCH_MODE_SLEEP);
}

ZTEST(watch_ui, test_seconds_view_disabled)
{
	cfg.seconds_ms = 0;
	set_clock(HMS(1, 2, 3));
	press(WATCH_KEY_SET);
	assert_mode(WATCH_MODE_SHOW);
	press(WATCH_KEY_SET);
	assert_mode(WATCH_MODE_SHOW);
}

ZTEST(watch_ui, test_held_set_does_not_keep_display_on)
{
	set_clock(HMS(1, 2, 3));
	press(WATCH_KEY_MODE);
	int64_t start = g_now;

	key(WATCH_KEY_SET, WATCH_KEY_PRESS);
	assert_mode(WATCH_MODE_SECONDS);
	for (int i = 0; i < 20; i++) {
		run_to(g_now + 150);
		key(WATCH_KEY_SET, i ? WATCH_KEY_REPEAT : WATCH_KEY_LONG);
	}
	run_to(start + SECONDS);
	assert_mode(WATCH_MODE_SLEEP);
}

ZTEST(watch_ui, test_display_written_only_on_change)
{
	set_clock(HMS(13, 37, 0));
	press(WATCH_KEY_MODE);
	int writes = display_writes;

	press(WATCH_KEY_MODE); /* same frame */
	zassert_equal(display_writes, writes);
}

ZTEST(watch_ui, test_prompt_set_at_boot)
{
	watch_ui_prompt_set(&ui, g_now);
	assert_mode(WATCH_MODE_SET_HOUR);
	assert_display(0, WATCH_MINUTE_MASK);
	run_to(g_now + SET_TIMEOUT);
	assert_mode(WATCH_MODE_SLEEP);
	zassert_equal(set_calls, 0);
}

/* --- End to end: raw edges -> watch_keys -> watch_ui */

static struct watch_keys keys;
static bool pin[WATCH_KEY_COUNT];

static const struct watch_keys_cfg keys_cfg = {
	.debounce_ms = 20,
	.stuck_ms = 15000,
	.key = {
		[WATCH_KEY_MODE] = {.long_ms = 1500, .repeat_ms = 0},
		[WATCH_KEY_SET] = {.long_ms = 500, .repeat_ms = 150},
	},
};

static bool pin_read(void *ctx, enum watch_key k)
{
	ARG_UNUSED(ctx);
	return pin[k];
}

static void to_ui(void *ctx, enum watch_key k, enum watch_key_evt evt, int64_t now)
{
	ARG_UNUSED(ctx);
	watch_ui_key(&ui, k, evt, now);
}

/* The main loop: run both state machines at every deadline up to @p t. */
static void loop_to(int64_t t)
{
	for (;;) {
		int64_t d = MIN(watch_keys_deadline(&keys), watch_ui_deadline(&ui));

		if (d > t) {
			break;
		}
		g_now = d;
		watch_keys_process(&keys, g_now);
		watch_ui_process(&ui, g_now);
	}
	g_now = t;
}

static void hold(enum watch_key k, int64_t ms)
{
	pin[k] = true;
	watch_keys_edge(&keys, k, g_now);
	loop_to(g_now + ms);
	pin[k] = false;
	watch_keys_edge(&keys, k, g_now);
	loop_to(g_now + 100);
}

ZTEST(watch_ui, test_end_to_end_set_from_raw_edges)
{
	memset(pin, 0, sizeof(pin));
	watch_keys_init(&keys, &keys_cfg, pin_read, to_ui, NULL);
	set_clock(HMS(8, 50, 0));

	hold(WATCH_KEY_MODE, 2000); /* show, then hold into set-hour */
	assert_mode(WATCH_MODE_SET_HOUR);
	hold(WATCH_KEY_SET, 80); /* 8 -> 9 */
	hold(WATCH_KEY_MODE, 80); /* -> minutes */
	assert_mode(WATCH_MODE_SET_MINUTE);
	/* Hold SET: +1 at press, +1 at 500 ms, then every 150 ms: 3 more by 970 ms. */
	hold(WATCH_KEY_SET, 1000);
	hold(WATCH_KEY_MODE, 80); /* commit */

	zassert_equal(set_calls, 1);
	zassert_equal(last_set.hour, 9);
	zassert_equal(last_set.min, 50 + 5);
	assert_mode(WATCH_MODE_SHOW);

	loop_to(g_now + SHOW);
	assert_mode(WATCH_MODE_SLEEP);
	zassert_equal(MIN(watch_keys_deadline(&keys), watch_ui_deadline(&ui)), WATCH_NEVER,
		      "asleep with nothing pending: free to enter STOP");
}

ZTEST_SUITE(watch_ui, NULL, NULL, before, NULL, NULL);
