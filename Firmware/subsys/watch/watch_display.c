/*
 * Copyright (c) 2026 PenEngineering S.R.L
 * SPDX-License-Identifier: Apache-2.0
 *
 * Binary Watch — LED rows. Each LED hangs off its own GPIO through 1 kΩ
 * (anode side), so a row is just a binary number written pin by pin.
 */

#include <watch/watch.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

LOG_MODULE_DECLARE(watch, CONFIG_BINARY_WATCH_LOG_LEVEL);

#define DISPLAY_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(penengineering_binary_watch_display)

BUILD_ASSERT(DT_NODE_EXISTS(DISPLAY_NODE), "no penengineering,binary-watch-display node");
BUILD_ASSERT(DT_PROP_LEN(DISPLAY_NODE, hour_gpios) == 5, "hour row needs 5 LEDs (16..1)");
BUILD_ASSERT(DT_PROP_LEN(DISPLAY_NODE, minute_gpios) == 6, "minute row needs 6 LEDs (32..1)");

#define LED_SPEC(node_id, prop, idx) GPIO_DT_SPEC_GET_BY_IDX(node_id, prop, idx)

/* MSB first, as listed in the devicetree. */
static const struct gpio_dt_spec hour_led[] = {
	DT_FOREACH_PROP_ELEM_SEP(DISPLAY_NODE, hour_gpios, LED_SPEC, (,))
};
static const struct gpio_dt_spec minute_led[] = {
	DT_FOREACH_PROP_ELEM_SEP(DISPLAY_NODE, minute_gpios, LED_SPEC, (,))
};

static int configure_row(const struct gpio_dt_spec *row, size_t n)
{
	for (size_t i = 0; i < n; i++) {
		if (!gpio_is_ready_dt(&row[i])) {
			return -ENODEV;
		}

		int err = gpio_pin_configure_dt(&row[i], GPIO_OUTPUT_INACTIVE);

		if (err) {
			return err;
		}
	}
	return 0;
}

static void write_row(const struct gpio_dt_spec *row, size_t n, uint8_t value)
{
	for (size_t i = 0; i < n; i++) {
		(void)gpio_pin_set_dt(&row[i], (value >> (n - 1 - i)) & 1);
	}
}

int watch_display_init(void)
{
	int err = configure_row(hour_led, ARRAY_SIZE(hour_led));

	if (!err) {
		err = configure_row(minute_led, ARRAY_SIZE(minute_led));
	}
	if (err) {
		LOG_ERR("LED init failed (%d)", err);
	}
	return err;
}

void watch_display_show(uint8_t hour, uint8_t minute)
{
	write_row(hour_led, ARRAY_SIZE(hour_led), hour);
	write_row(minute_led, ARRAY_SIZE(minute_led), minute);
}

void watch_display_lamp_test(uint32_t step_ms)
{
	for (int i = ARRAY_SIZE(hour_led) - 1; i >= 0; i--) {
		watch_display_show(BIT(i), 0);
		k_msleep(step_ms);
	}
	for (int i = ARRAY_SIZE(minute_led) - 1; i >= 0; i--) {
		watch_display_show(0, BIT(i));
		k_msleep(step_ms);
	}
	watch_display_show(0, 0);
}
