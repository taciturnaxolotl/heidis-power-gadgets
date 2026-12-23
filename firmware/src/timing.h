#ifndef TIMING_H
#define TIMING_H

#include <stdbool.h>
#include <stdint.h>

/* True once `cond` has been true without a break for `ms`. */
typedef struct { uint32_t since; bool running; } held_t;

static inline bool held(held_t *h, bool cond, uint32_t now, uint32_t ms) {
    if (!cond) {
        h->running = false;
        return false;
    }
    if (!h->running) {
        h->running = true;
        h->since = now;
    }
    return now - h->since >= ms;
}

#endif
