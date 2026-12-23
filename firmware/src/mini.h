#ifndef MINI_H
#define MINI_H

#include "board.h"

typedef enum { RAIL_3V3, RAIL_5V, RAIL_9V, RAIL_12V, RAILS } rail_t;

/* LEDs: bit 0-3 are the rails, in order. */
#define LED_RED 0x10
#define LED_RAIL(r) (uint8_t)(1 << (r))

typedef enum {
    ST_BOOT,         /* output held off after a reset */
    ST_PICK,         /* new module, nothing chosen yet */
    ST_CHOOSING,     /* tapping through the rails */
    ST_OFF_WAIT,     /* switching sequence, docs/spec.md 2.1 */
    ST_DISCHARGE,
    ST_REBOUND,
    ST_SOURCE,
    ST_NEGOTIATE,
    ST_DRAIN,        /* emptying the input capacitors after a step down */
    ST_RAW_RAMP,
    ST_BUCK,
    ST_3V3_RAMP,
    ST_ON,
    ST_UNAVAILABLE,  /* the charger can't supply the chosen rail */
    ST_FOREIGN,      /* something else is powering the output */
    ST_OVLO,         /* input overvoltage, waiting for it to pass */
    ST_BACKOFF,      /* waiting to retry after a fault */
    ST_LATCHED,      /* out of retries */
} mini_state_t;

typedef enum {
    FAULT_NONE, FAULT_OVERLOAD, FAULT_SAG, FAULT_CONTRACT, FAULT_PD_CHIP,
    FAULT_OVERVOLTAGE, FAULT_BUCK, FAULT_DISCHARGE, FAULT_HANG,
} mini_fault_t;

/* For tests and the debugger. */
mini_state_t mini_state(void);
mini_fault_t mini_fault(void);

#endif
