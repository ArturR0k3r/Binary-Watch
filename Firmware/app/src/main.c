/*
 * Copyright (c) 2026 PenEngineering S.R.L
 * SPDX-License-Identifier: Apache-2.0
 *
 * Binary Watch firmware entry point and event loop.
 *
 * Everything runs on the main thread: button edges (from the EXTI ISR),
 * debouncing (watch_keys) and the UI (watch_ui) are driven by one loop that
 * sleeps until the nearest deadline. With no deadline at all — display off,
 * no key held — it waits forever and the idle thread drops into STOP1.
 *
 * The G030 has no LPTIM, so the kernel tick is SysTick and SysTick halts in
 * STOP. The loop therefore holds a PM lock (no STOP, plain WFI sleep) while
 * any timeout is pending, and releases it only for the indefinite wait. Kernel
 * uptime pauses in STOP; that is fine, wall time lives in the RTC.
 */

#include <watch/watch.h>

#include <app_version.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/pm/policy.h>
#include <zephyr/sys/util.h>

LOG_MODULE_REGISTER(watch, CONFIG_BINARY_WATCH_LOG_LEVEL);

static const struct watch_keys_cfg keys_cfg = {
	.debounce_ms = CONFIG_BINARY_WATCH_DEBOUNCE_MS,
	.stuck_ms = CONFIG_BINARY_WATCH_KEY_STUCK_MS,
	.key = {
		[WATCH_KEY_MODE] = {
			.long_ms = CONFIG_BINARY_WATCH_MODE_HOLD_MS,
			.repeat_ms = 0,
		},
		[WATCH_KEY_SET] = {
			.long_ms = CONFIG_BINARY_WATCH_SET_REPEAT_DELAY_MS,
			.repeat_ms = CONFIG_BINARY_WATCH_SET_REPEAT_MS,
		},
	},
};

static const struct watch_ui_cfg ui_cfg = {
	.show_ms = CONFIG_BINARY_WATCH_SHOW_MS,
	.seconds_ms = CONFIG_BINARY_WATCH_SECONDS_MS,
	.set_timeout_ms = CONFIG_BINARY_WATCH_SET_TIMEOUT_MS,
	.blink_ms = CONFIG_BINARY_WATCH_BLINK_MS,
	.hour12 = IS_ENABLED(CONFIG_BINARY_WATCH_12H),
};

static struct watch_keys keys;
static struct watch_ui ui;

static int ui_get_time(void *ctx, struct watch_time *t)
{
	ARG_UNUSED(ctx);
	return watch_clock_get(t);
}

static int ui_set_time(void *ctx, const struct watch_time *t)
{
	ARG_UNUSED(ctx);
	return watch_clock_set(t);
}

static void ui_display(void *ctx, uint8_t hour, uint8_t minute)
{
	ARG_UNUSED(ctx);
	watch_display_show(hour, minute);
}

static const struct watch_ui_ops ui_ops = {
	.get_time = ui_get_time,
	.set_time = ui_set_time,
	.display = ui_display,
};

static bool key_read(void *ctx, enum watch_key key)
{
	ARG_UNUSED(ctx);
	return watch_buttons_pressed(key);
}

static void key_emit(void *ctx, enum watch_key key, enum watch_key_evt evt, int64_t now)
{
	ARG_UNUSED(ctx);
	LOG_DBG("key %d evt %d", key, evt);
	watch_ui_key(&ui, key, evt, now);
}

/* Allow or forbid STOP: only when nothing is waiting on the kernel tick. */
static void stay_awake(bool awake)
{
	static bool locked;

	if (awake == locked) {
		return;
	}
	locked = awake;

#if defined(CONFIG_PM)
	if (awake) {
		pm_policy_state_lock_get(PM_STATE_SUSPEND_TO_IDLE, PM_ALL_SUBSTATES);
	} else {
		pm_policy_state_lock_put(PM_STATE_SUSPEND_TO_IDLE, PM_ALL_SUBSTATES);
	}
#endif
}

int main(void)
{
	struct watch_time now_time;
	int err;

	/* Boot uses k_msleep() (lamp test): no STOP until the loop decides. */
	stay_awake(true);

	LOG_INF("Binary Watch rev A1, fw %s", APP_VERSION_STRING);

	err = watch_display_init();
	if (!err) {
		err = watch_clock_init();
	}
	if (!err) {
		err = watch_buttons_init();
	}
	if (err) {
		/* Nothing useful to do; let the idle thread park the MCU. */
		stay_awake(false);
		return err;
	}

	if (IS_ENABLED(CONFIG_BINARY_WATCH_LAMP_TEST)) {
		watch_display_lamp_test(CONFIG_BINARY_WATCH_LAMP_TEST_STEP_MS);
	}

	watch_keys_init(&keys, &keys_cfg, key_read, key_emit, NULL);
	watch_ui_init(&ui, &ui_cfg, &ui_ops, NULL, k_uptime_get());

	if (watch_clock_get(&now_time) < 0) {
		/* Fresh cell: the calendar is cleared. Ask for the time right away. */
		LOG_INF("clock not set");
		watch_ui_prompt_set(&ui, k_uptime_get());
	}

	for (;;) {
		int64_t now = k_uptime_get();
		int64_t deadline = MIN(watch_keys_deadline(&keys), watch_ui_deadline(&ui));
		k_timeout_t timeout;
		uint32_t edges;

		if (deadline == WATCH_NEVER) {
			stay_awake(false);
			timeout = K_FOREVER;
		} else {
			stay_awake(true);
			timeout = K_MSEC(CLAMP(deadline - now, 0, INT32_MAX));
		}

		edges = watch_buttons_wait(timeout);

		now = k_uptime_get();
		for (int i = 0; i < WATCH_KEY_COUNT; i++) {
			if (edges & BIT(i)) {
				watch_keys_edge(&keys, (enum watch_key)i, now);
			}
		}
		watch_keys_process(&keys, now);
		watch_ui_process(&ui, now);
	}

	return 0;
}
