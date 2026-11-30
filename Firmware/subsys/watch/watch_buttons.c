/*
 * Copyright (c) 2026 PenEngineering S.R.L
 * SPDX-License-Identifier: Apache-2.0
 *
 * Binary Watch — MODE / SET pushers. Active low with the internal pull-ups
 * (the switches short to GND). The ISR only records which key had an edge;
 * debouncing happens in thread context (watch_keys.c), which samples the pin
 * itself, so coalescing several edges into one bit loses nothing.
 */

#include <watch/watch.h>

#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>

LOG_MODULE_DECLARE(watch, CONFIG_BINARY_WATCH_LOG_LEVEL);

BUILD_ASSERT(DT_NODE_EXISTS(DT_ALIAS(watch_mode)), "alias watch-mode missing");
BUILD_ASSERT(DT_NODE_EXISTS(DT_ALIAS(watch_set)), "alias watch-set missing");

static const struct gpio_dt_spec button[WATCH_KEY_COUNT] = {
	[WATCH_KEY_MODE] = GPIO_DT_SPEC_GET(DT_ALIAS(watch_mode), gpios),
	[WATCH_KEY_SET] = GPIO_DT_SPEC_GET(DT_ALIAS(watch_set), gpios),
};

static struct gpio_callback button_cb[WATCH_KEY_COUNT];
static atomic_t edges;
static K_SEM_DEFINE(edge_sem, 0, 1);

static void on_edge(const struct device *port, struct gpio_callback *cb, gpio_port_pins_t pins)
{
	ARG_UNUSED(port);
	ARG_UNUSED(pins);

	atomic_set_bit(&edges, (int)(cb - button_cb));
	k_sem_give(&edge_sem);
}

int watch_buttons_init(void)
{
	for (int i = 0; i < WATCH_KEY_COUNT; i++) {
		const struct gpio_dt_spec *b = &button[i];
		int err;

		if (!gpio_is_ready_dt(b)) {
			LOG_ERR("button %d: GPIO not ready", i);
			return -ENODEV;
		}

		err = gpio_pin_configure_dt(b, GPIO_INPUT);
		if (!err) {
			gpio_init_callback(&button_cb[i], on_edge, BIT(b->pin));
			err = gpio_add_callback_dt(b, &button_cb[i]);
		}
		if (!err) {
			err = gpio_pin_interrupt_configure_dt(b, GPIO_INT_EDGE_BOTH);
		}
		if (err) {
			LOG_ERR("button %d: init failed (%d)", i, err);
			return err;
		}
	}
	return 0;
}

bool watch_buttons_pressed(enum watch_key key)
{
	return gpio_pin_get_dt(&button[key]) > 0;
}

uint32_t watch_buttons_wait(k_timeout_t timeout)
{
	(void)k_sem_take(&edge_sem, timeout);
	return (uint32_t)atomic_clear(&edges);
}
