#include "button.h"

btn_event_t button_poll(button_t *b, bool pressed, uint32_t now) {
    bool was = b->down;
    if (held(&b->change, pressed != b->down, now, BTN_DEBOUNCE_MS)) {
        b->down = pressed;
        b->change.running = false;
    }

    if (!b->down) {
        bool tap = was && b->armed && now - b->pressed_at < BTN_TAP_MAX_MS;
        /* Only a debounced release arms it, not the first reading at boot. */
        if (!pressed) b->armed = true;
        return tap ? BTN_TAP : BTN_NONE;
    }
    if (!was) {
        b->pressed_at = now;
        return b->armed ? BTN_PRESS : BTN_NONE;
    }
    if (b->armed && now - b->pressed_at >= BTN_LONG_MS) {
        b->armed = false;
        return BTN_LONG;
    }
    return BTN_NONE;
}
