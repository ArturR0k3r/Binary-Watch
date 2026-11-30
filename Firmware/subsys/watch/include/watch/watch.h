/*
 * Copyright (c) 2026 PenEngineering S.R.L
 * SPDX-License-Identifier: Apache-2.0
 *
 * Binary Watch — hardware side: LEDs, buttons, RTC.
 */

#ifndef WATCH_WATCH_H_
#define WATCH_WATCH_H_

#include <stdbool.h>
#include <stdint.h>

#include <zephyr/kernel.h>

#include <watch/watch_keys.h>
#include <watch/watch_ui.h>

/* --- watch_display.c: 11 LEDs on the penengineering,binary-watch-display node */

/** Configures every LED pin as an output, off. */
int watch_display_init(void);

/** Hour row shows @p hour in binary (MSB = 16), minute row @p minute (MSB = 32). */
void watch_display_show(uint8_t hour, uint8_t minute);

/** Lights each LED in turn (hours MSB first, then minutes), then all off. */
void watch_display_lamp_test(uint32_t step_ms);

/* --- watch_buttons.c: MODE / SET (aliases watch-mode, watch-set) */

/** Pins as inputs, interrupts on both edges (EXTI: wakes the MCU from STOP). */
int watch_buttons_init(void);

/** Raw level: true if the key is pressed now. */
bool watch_buttons_pressed(enum watch_key key);

/**
 * Waits for button edges. Returns a bit mask (BIT(enum watch_key)) of keys
 * with at least one edge since the last call, or 0 on timeout.
 */
uint32_t watch_buttons_wait(k_timeout_t timeout);

/* --- watch_clock.c: time of day on the RTC (alias rtc) */

/** Checks the RTC and applies the configured calibration. */
int watch_clock_init(void);

/** 0 and the time, -ENODATA if it was never set (backup domain reset), -errno. */
int watch_clock_get(struct watch_time *t);

int watch_clock_set(const struct watch_time *t);

#endif /* WATCH_WATCH_H_ */
