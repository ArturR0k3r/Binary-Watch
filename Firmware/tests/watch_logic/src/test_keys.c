/*
 * Copyright (c) 2026 PenEngineering S.R.L
 * SPDX-License-Identifier: Apache-2.0
 *
 * watch_keys: debounce, long press, auto-repeat, stuck keys.
 */

#include <zephyr/ztest.h>

#include <watch/watch_keys.h>

#define DEBOUNCE 20
#define MODE_LONG 1500
#define SET_LONG 500
#define SET_REPEAT 150
#define STUCK 15000

static const struct watch_keys_cfg cfg = {
	.debounce_ms = DEBOUNCE,
	.stuck_ms = STUCK,
	.key = {
		[WATCH_KEY_MODE] = {.long_ms = MODE_LONG, .repeat_ms = 0},
		[WATCH_KEY_SET] = {.long_ms = SET_LONG, .repeat_ms = SET_REPEAT},
	},
};

struct ev {
	enum watch_key key;
	enum watch_key_evt evt;
	int64_t at;
};

static struct watch_keys keys;
static bool level[WATCH_KEY_COUNT];
static struct ev log_[256]; /* a stuck SET repeats ~100 times before going quiet */
static int n_ev;

static bool fake_read(void *ctx, enum watch_key key)
{
	ARG_UNUSED(ctx);
	return level[key];
}

static void fake_emit(void *ctx, enum watch_key key, enum watch_key_evt evt, int64_t now)
{
	ARG_UNUSED(ctx);
	zassert_true(n_ev < ARRAY_SIZE(log_), "event log overflow");
	log_[n_ev++] = (struct ev){key, evt, now};
}

/* Pin changes level at @p t: report the edge, as the ISR would. */
static void set_level(enum watch_key key, bool pressed, int64_t t)
{
	level[key] = pressed;
	watch_keys_edge(&keys, key, t);
}

/* Run the debouncer at every deadline up to and including @p until. */
static void run_until(int64_t until)
{
	int64_t t;

	while ((t = watch_keys_deadline(&keys)) <= until) {
		watch_keys_process(&keys, t);
	}
}

static void expect(int i, enum watch_key key, enum watch_key_evt evt, int64_t at)
{
	zassert_true(i < n_ev, "missing event %d (have %d)", i, n_ev);
	zassert_equal(log_[i].key, key, "event %d key", i);
	zassert_equal(log_[i].evt, evt, "event %d: evt %d, want %d", i, log_[i].evt, evt);
	zassert_equal(log_[i].at, at, "event %d at %lld, want %lld", i, log_[i].at, at);
}

static void before(void *f)
{
	ARG_UNUSED(f);
	memset(level, 0, sizeof(level));
	n_ev = 0;
	watch_keys_init(&keys, &cfg, fake_read, fake_emit, NULL);
}

ZTEST(watch_keys, test_idle_has_no_deadline)
{
	zassert_equal(watch_keys_deadline(&keys), WATCH_NEVER);
}

ZTEST(watch_keys, test_press_after_debounce)
{
	set_level(WATCH_KEY_MODE, true, 1000);
	watch_keys_process(&keys, 1000 + DEBOUNCE - 1);
	zassert_equal(n_ev, 0, "fired before the pin settled");

	run_until(1000 + DEBOUNCE);
	zassert_equal(n_ev, 1);
	expect(0, WATCH_KEY_MODE, WATCH_KEY_PRESS, 1000 + DEBOUNCE);
}

ZTEST(watch_keys, test_bounce_gives_one_press)
{
	set_level(WATCH_KEY_SET, true, 0);
	set_level(WATCH_KEY_SET, false, 3);
	set_level(WATCH_KEY_SET, true, 7);
	set_level(WATCH_KEY_SET, false, 9);
	set_level(WATCH_KEY_SET, true, 12);

	run_until(12 + DEBOUNCE - 1);
	zassert_equal(n_ev, 0, "settle time must restart on every edge");
	run_until(12 + DEBOUNCE);
	zassert_equal(n_ev, 1);
	expect(0, WATCH_KEY_SET, WATCH_KEY_PRESS, 12 + DEBOUNCE);
}

ZTEST(watch_keys, test_tap_shorter_than_debounce_is_ignored)
{
	set_level(WATCH_KEY_MODE, true, 0);
	set_level(WATCH_KEY_MODE, false, 10);
	run_until(1000);
	zassert_equal(n_ev, 0);
	zassert_equal(watch_keys_deadline(&keys), WATCH_NEVER);
}

ZTEST(watch_keys, test_mode_long_press_no_repeat)
{
	set_level(WATCH_KEY_MODE, true, 0);
	run_until(10000);

	zassert_equal(n_ev, 2);
	expect(0, WATCH_KEY_MODE, WATCH_KEY_PRESS, DEBOUNCE);
	expect(1, WATCH_KEY_MODE, WATCH_KEY_LONG, DEBOUNCE + MODE_LONG);
	zassert_equal(watch_keys_deadline(&keys), WATCH_NEVER,
		      "MODE has no repeat: nothing to wait for while held");

	set_level(WATCH_KEY_MODE, false, 10000);
	run_until(20000);
	zassert_equal(n_ev, 3);
	expect(2, WATCH_KEY_MODE, WATCH_KEY_RELEASE, 10000 + DEBOUNCE);
}

ZTEST(watch_keys, test_set_auto_repeat)
{
	set_level(WATCH_KEY_SET, true, 0);
	run_until(DEBOUNCE + SET_LONG + 2 * SET_REPEAT);

	zassert_equal(n_ev, 4);
	expect(0, WATCH_KEY_SET, WATCH_KEY_PRESS, DEBOUNCE);
	expect(1, WATCH_KEY_SET, WATCH_KEY_LONG, DEBOUNCE + SET_LONG);
	expect(2, WATCH_KEY_SET, WATCH_KEY_REPEAT, DEBOUNCE + SET_LONG + SET_REPEAT);
	expect(3, WATCH_KEY_SET, WATCH_KEY_REPEAT, DEBOUNCE + SET_LONG + 2 * SET_REPEAT);

	set_level(WATCH_KEY_SET, false, 1000);
	run_until(2000);
	expect(n_ev - 1, WATCH_KEY_SET, WATCH_KEY_RELEASE, 1000 + DEBOUNCE);
	zassert_equal(watch_keys_deadline(&keys), WATCH_NEVER);
}

ZTEST(watch_keys, test_stuck_key_goes_quiet)
{
	set_level(WATCH_KEY_SET, true, 0);
	run_until(10 * STUCK);

	zassert_equal(watch_keys_deadline(&keys), WATCH_NEVER,
		      "a stuck key must not keep the MCU awake");
	zassert_true(log_[n_ev - 1].at <= DEBOUNCE + STUCK, "events after the stuck limit");

	/* Released at last: back to normal. */
	int before_release = n_ev;

	set_level(WATCH_KEY_SET, false, 10 * STUCK);
	run_until(11 * STUCK);
	zassert_equal(n_ev, before_release + 1);
	expect(n_ev - 1, WATCH_KEY_SET, WATCH_KEY_RELEASE, 10 * STUCK + DEBOUNCE);
}

ZTEST(watch_keys, test_release_without_edge_is_caught)
{
	set_level(WATCH_KEY_SET, true, 0);
	run_until(DEBOUNCE);
	zassert_equal(n_ev, 1);

	level[WATCH_KEY_SET] = false; /* edge lost */
	run_until(DEBOUNCE + SET_LONG);
	zassert_equal(n_ev, 2);
	expect(1, WATCH_KEY_SET, WATCH_KEY_RELEASE, DEBOUNCE + SET_LONG);
	zassert_equal(watch_keys_deadline(&keys), WATCH_NEVER);
}

ZTEST(watch_keys, test_key_held_at_boot_gives_no_press_or_long)
{
	level[WATCH_KEY_MODE] = true;
	watch_keys_init(&keys, &cfg, fake_read, fake_emit, NULL);
	run_until(10000);
	zassert_equal(n_ev, 0);

	set_level(WATCH_KEY_MODE, false, 10000);
	run_until(20000);
	zassert_equal(n_ev, 1);
	expect(0, WATCH_KEY_MODE, WATCH_KEY_RELEASE, 10000 + DEBOUNCE);
}

ZTEST(watch_keys, test_keys_are_independent)
{
	set_level(WATCH_KEY_MODE, true, 0);
	set_level(WATCH_KEY_SET, true, 5);
	run_until(5 + DEBOUNCE);

	zassert_equal(n_ev, 2);
	expect(0, WATCH_KEY_MODE, WATCH_KEY_PRESS, DEBOUNCE);
	expect(1, WATCH_KEY_SET, WATCH_KEY_PRESS, 5 + DEBOUNCE);
}

ZTEST_SUITE(watch_keys, NULL, NULL, before, NULL, NULL);
