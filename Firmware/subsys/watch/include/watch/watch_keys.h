/*
 * Copyright (c) 2026 PenEngineering S.R.L
 * SPDX-License-Identifier: Apache-2.0
 *
 * Binary Watch — button debouncer: debounce, long press, auto-repeat.
 *
 * No hardware access and no Zephyr dependency, so it runs under ztest on
 * native_sim. The caller reports raw edges and the time; the debouncer reads
 * the debounced level back through a callback and emits key events.
 */

#ifndef WATCH_KEYS_H_
#define WATCH_KEYS_H_

#include <stdbool.h>
#include <stdint.h>

/** Deadline value meaning "nothing scheduled". */
#define WATCH_NEVER INT64_MAX

enum watch_key {
	WATCH_KEY_MODE, /* SW1, 12 o'clock */
	WATCH_KEY_SET,  /* SW2, 6 o'clock */
	WATCH_KEY_COUNT,
};

enum watch_key_evt {
	WATCH_KEY_PRESS,
	WATCH_KEY_RELEASE,
	/** Held for the key's long_ms, once per press. */
	WATCH_KEY_LONG,
	/** Every repeat_ms after LONG while still held (if repeat_ms != 0). */
	WATCH_KEY_REPEAT,
};

struct watch_key_cfg {
	uint32_t long_ms;
	/** 0: no auto-repeat, LONG is the last event before RELEASE. */
	uint32_t repeat_ms;
};

struct watch_keys_cfg {
	/** The pin must be quiet this long after an edge before it is sampled. */
	uint32_t debounce_ms;
	/**
	 * A key held longer than this stops producing LONG/REPEAT and stops
	 * keeping the MCU awake (a strap pressing on a pusher), until it is
	 * released.
	 */
	uint32_t stuck_ms;
	struct watch_key_cfg key[WATCH_KEY_COUNT];
};

/** Returns true if the key is pressed now (raw pin level). */
typedef bool (*watch_keys_read_t)(void *ctx, enum watch_key key);
typedef void (*watch_keys_emit_t)(void *ctx, enum watch_key key, enum watch_key_evt evt,
				  int64_t now);

struct watch_keys {
	const struct watch_keys_cfg *cfg;
	watch_keys_read_t read;
	watch_keys_emit_t emit;
	void *ctx;
	struct {
		int64_t settle_at;  /* sample the pin then (WATCH_NEVER: no edge pending) */
		int64_t hold_at;    /* next LONG/REPEAT (WATCH_NEVER: none) */
		int64_t pressed_at; /* debounced press time */
		bool pressed;       /* debounced level */
		bool long_sent;
	} key[WATCH_KEY_COUNT];
};

/**
 * Starts from the current pin levels. A key already held at init produces no
 * events until it has been released.
 */
void watch_keys_init(struct watch_keys *keys, const struct watch_keys_cfg *cfg,
		     watch_keys_read_t read, watch_keys_emit_t emit, void *ctx);

/** An edge (either direction) was seen on @p key at @p now. */
void watch_keys_edge(struct watch_keys *keys, enum watch_key key, int64_t now);

/** Runs everything due at @p now; emits events through the callback. */
void watch_keys_process(struct watch_keys *keys, int64_t now);

/** Earliest time watch_keys_process() has work, or WATCH_NEVER. */
int64_t watch_keys_deadline(const struct watch_keys *keys);

#endif /* WATCH_KEYS_H_ */
