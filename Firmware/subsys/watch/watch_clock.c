/*
 * Copyright (c) 2026 PenEngineering S.R.L
 * SPDX-License-Identifier: Apache-2.0
 *
 * Binary Watch — time of day on the STM32 RTC (LSE, 32.768 kHz).
 *
 * The RTC sits in the backup domain: it keeps running through resets and
 * STOP, and only a power loss (cell change) clears it. Zephyr's STM32 driver
 * leaves a running calendar alone at boot and reports a cleared one as
 * -ENODATA, which is how the UI knows to ask for the time. Only hours,
 * minutes and seconds are used; the date is set to a fixed, valid value.
 */

#include <watch/watch.h>

#include <zephyr/device.h>
#include <zephyr/drivers/rtc.h>
#include <zephyr/logging/log.h>

LOG_MODULE_DECLARE(watch, CONFIG_BINARY_WATCH_LOG_LEVEL);

static const struct device *const rtc = DEVICE_DT_GET(DT_ALIAS(rtc));

static void apply_calibration(void)
{
#if defined(CONFIG_BINARY_WATCH_RTC_CALIBRATION)
	int32_t now_ppb;
	int err;

	/* The driver rounds to its ~0.95 ppm step; rewriting CALR is harmless. */
	if (rtc_get_calibration(rtc, &now_ppb) == 0 &&
	    now_ppb == CONFIG_BINARY_WATCH_RTC_CALIBRATION_PPB) {
		return;
	}

	err = rtc_set_calibration(rtc, CONFIG_BINARY_WATCH_RTC_CALIBRATION_PPB);
	if (err) {
		LOG_ERR("RTC calibration failed (%d)", err);
	} else {
		LOG_INF("RTC calibration %d ppb", CONFIG_BINARY_WATCH_RTC_CALIBRATION_PPB);
	}
#endif
}

int watch_clock_init(void)
{
	if (!device_is_ready(rtc)) {
		LOG_ERR("RTC not ready");
		return -ENODEV;
	}

	apply_calibration();
	return 0;
}

int watch_clock_get(struct watch_time *t)
{
	struct rtc_time tm;
	int err = rtc_get_time(rtc, &tm);

	if (err) {
		return err;
	}

	t->hour = (uint8_t)tm.tm_hour;
	t->min = (uint8_t)tm.tm_min;
	t->sec = (uint8_t)tm.tm_sec;
	t->ms = (uint16_t)(tm.tm_nsec / 1000000);
	return 0;
}

int watch_clock_set(const struct watch_time *t)
{
	/* Thursday 2026-01-01: the RTC wants a valid date and weekday. */
	const struct rtc_time tm = {
		.tm_sec = t->sec,
		.tm_min = t->min,
		.tm_hour = t->hour,
		.tm_mday = 1,
		.tm_mon = 0,
		.tm_year = 2026 - 1900,
		.tm_wday = 4,
		.tm_yday = 0,
		.tm_isdst = -1,
		.tm_nsec = 0,
	};
	int err = rtc_set_time(rtc, &tm);

	if (err) {
		LOG_ERR("RTC set failed (%d)", err);
	} else {
		LOG_INF("time set %02u:%02u", t->hour, t->min);
	}
	return err;
}
