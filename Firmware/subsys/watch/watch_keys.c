/*
 * Copyright (c) 2026 PenEngineering S.R.L
 * SPDX-License-Identifier: Apache-2.0
 *
 * Binary Watch — button debouncer. See watch_keys.h.
 *
 * Debounce is "settle after the last edge": every edge pushes the sample
 * time out by debounce_ms, and the pin is read once it has been quiet that
 * long. Edges only schedule a sample, so coalesced or lost edge reports
 * cannot desynchronise the debounced level from the pin.
 */

#include <watch/watch_keys.h>

#include <stddef.h>

void watch_keys_init(struct watch_keys *keys, const struct watch_keys_cfg *cfg,
		     watch_keys_read_t read, watch_keys_emit_t emit, void *ctx)
{
	keys->cfg = cfg;
	keys->read = read;
	keys->emit = emit;
	keys->ctx = ctx;

	for (int i = 0; i < WATCH_KEY_COUNT; i++) {
		keys->key[i].settle_at = WATCH_NEVER;
		keys->key[i].hold_at = WATCH_NEVER;
		keys->key[i].pressed_at = 0;
		keys->key[i].pressed = read(ctx, (enum watch_key)i);
		/* Held at boot: no LONG for a press we never saw start. */
		keys->key[i].long_sent = true;
	}
}

void watch_keys_edge(struct watch_keys *keys, enum watch_key key, int64_t now)
{
	if ((unsigned int)key >= WATCH_KEY_COUNT) {
		return;
	}

	keys->key[key].settle_at = now + keys->cfg->debounce_ms;
}

static void settle(struct watch_keys *keys, enum watch_key key, int64_t now)
{
	const struct watch_key_cfg *kc = &keys->cfg->key[key];
	bool level = keys->read(keys->ctx, key);

	keys->key[key].settle_at = WATCH_NEVER;

	if (level == keys->key[key].pressed) {
		return; /* bounce, or a press/release shorter than the debounce */
	}

	keys->key[key].pressed = level;

	if (level) {
		keys->key[key].pressed_at = now;
		keys->key[key].hold_at = now + kc->long_ms;
		keys->key[key].long_sent = false;
		keys->emit(keys->ctx, key, WATCH_KEY_PRESS, now);
	} else {
		keys->key[key].hold_at = WATCH_NEVER;
		keys->emit(keys->ctx, key, WATCH_KEY_RELEASE, now);
	}
}

static void hold(struct watch_keys *keys, enum watch_key key, int64_t now)
{
	const struct watch_key_cfg *kc = &keys->cfg->key[key];

	if (!keys->read(keys->ctx, key)) {
		/* Released without a reported edge: catch up. */
		keys->key[key].pressed = false;
		keys->key[key].hold_at = WATCH_NEVER;
		keys->emit(keys->ctx, key, WATCH_KEY_RELEASE, now);
		return;
	}

	if (now - keys->key[key].pressed_at >= (int64_t)keys->cfg->stuck_ms) {
		/* Stuck: stay quiet until the release edge. */
		keys->key[key].hold_at = WATCH_NEVER;
		return;
	}

	if (!keys->key[key].long_sent) {
		keys->key[key].long_sent = true;
		keys->key[key].hold_at = kc->repeat_ms ? now + kc->repeat_ms : WATCH_NEVER;
		keys->emit(keys->ctx, key, WATCH_KEY_LONG, now);
	} else {
		keys->key[key].hold_at = now + kc->repeat_ms;
		keys->emit(keys->ctx, key, WATCH_KEY_REPEAT, now);
	}
}

void watch_keys_process(struct watch_keys *keys, int64_t now)
{
	for (int i = 0; i < WATCH_KEY_COUNT; i++) {
		enum watch_key key = (enum watch_key)i;

		if (keys->key[i].settle_at <= now) {
			settle(keys, key, now);
		}
		/* While an edge is settling the level is unknown: hold timing waits. */
		if (keys->key[i].settle_at == WATCH_NEVER && keys->key[i].hold_at <= now) {
			hold(keys, key, now);
		}
	}
}

int64_t watch_keys_deadline(const struct watch_keys *keys)
{
	int64_t deadline = WATCH_NEVER;

	for (int i = 0; i < WATCH_KEY_COUNT; i++) {
		int64_t t = keys->key[i].settle_at != WATCH_NEVER ? keys->key[i].settle_at
								  : keys->key[i].hold_at;

		if (t < deadline) {
			deadline = t;
		}
	}

	return deadline;
}
