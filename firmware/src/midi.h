#ifndef MIDI_H
#define MIDI_H

#include "board.h"

#define LED_9V 0x01
#define LED_12V 0x02
#define LED_WEAK 0x04

/* The Midi's 5V and 3V3 rails run without firmware. This is RAW only. */
typedef enum {
    ST_BOOT,
    ST_OFF,
    ST_STARTING,   /* RAW pressed, waiting for the output to be empty */
    ST_RAMP,
    ST_ON,
    ST_TRIPPED,    /* fault: off, red held on until a button is pressed */
    ST_FOREIGN,    /* another supply is on RAW */
} midi_state_t;

midi_state_t midi_state(void);

#endif
