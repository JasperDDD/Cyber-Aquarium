#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { KEY_NONE, KEY_CLICK, KEY_RELEASE_TO_STOP, KEY_STOP } key_event_t;
typedef struct {
    uint32_t timeout_ms, edge_ms, pressed_ms, activity_ms;
    bool raw, pressed, armed, pending, stopped;
} power_key_t;

static inline key_event_t power_key_step(power_key_t *k, uint32_t now, bool down)
{
    if (k->stopped) return KEY_NONE;
    if (down != k->raw) {
        k->raw = down;
        k->edge_ms = now;
    }
    // Ignore the entire power-on press, including a long programming hold.
    if (!k->armed) {
        if (!down && now - k->edge_ms >= 30) {
            k->armed = true;
            k->activity_ms = now;
        }
        return KEY_NONE;
    }
    if (down != k->pressed && now - k->edge_ms >= 30) {
        k->pressed = down;
        if (down) {
            k->pressed_ms = now;
        } else {
            k->activity_ms = now;
            if (k->pending) {
                k->stopped = true;
                return KEY_STOP;
            }
            return KEY_CLICK;
        }
    }
    if (down && k->pressed && !k->pending && now - k->pressed_ms >= 2000) {
        k->pending = true;
        return KEY_RELEASE_TO_STOP;
    }
    if (!down && !k->pressed && k->timeout_ms && now - k->activity_ms >= k->timeout_ms) {
        k->stopped = true;
        return KEY_STOP;
    }
    return KEY_NONE;
}
