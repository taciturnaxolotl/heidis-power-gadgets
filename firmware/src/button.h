#ifndef BUTTON_H
#define BUTTON_H

#include "timing.h"

/* A press is always followed by a tap, a long press, or nothing. */
typedef enum { BTN_NONE, BTN_PRESS, BTN_TAP, BTN_LONG } btn_event_t;

typedef struct {
    held_t change;
    uint32_t pressed_at;
    bool down;
    bool armed;  /* false until released, so a stuck button does nothing */
} button_t;

#define BTN_DEBOUNCE_MS 20
#define BTN_TAP_MAX_MS 1000
#define BTN_LONG_MS 2000

btn_event_t button_poll(button_t *b, bool pressed, uint32_t now);

#endif
