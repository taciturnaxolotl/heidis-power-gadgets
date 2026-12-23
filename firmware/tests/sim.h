/* A simulated board: charger, HUSB238, eFuses, regulator, output capacitor and
 * load. It implements hal.h, and checks on every step that the firmware never
 * does anything that could hurt the board or the circuit on it. */
#ifndef SIM_H
#define SIM_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "board.h"
#include "hal.h"

typedef struct {
    /* the charger */
    uint16_t offer_ma[3];   /* 5V, 9V, 12V; all 0 for a legacy charger */
    uint8_t legacy_code;    /* 0-3: 500mA, 1.5A, 2.4A, 3A */
    double stuck_v;         /* above 0: gives this whatever is asked */
    double droop;           /* volts lost in the cable and charger */
    bool deaf;              /* never answers a request */

    /* the output */
    double load_a;          /* constant current, once there is voltage */
    double load_ohm;        /* 0 for none */
    double cap_uf;
    double foreign_v;       /* a supply connected to the output */

    /* the board */
    bool i2c_dead;
    bool low_vdd;
    bool btn_a, btn_b;
    bool midi;

    /* results */
    double vbus, vbus_sw, vbuck, vout;
    double vout_peak;
    uint8_t leds;
    bool out[5];
    uint8_t contract;       /* 0 none, 1-3 as the chip reports it */
    int enables;            /* times an output was switched on */
    int requests;
    uint8_t flash[FLASH_PAGE * FLASH_PAGES];
    int flash_budget;       /* above 0: power dies after this many operations */
    bool flash_cut;
    uint32_t now;
} sim_t;

extern sim_t sim;

void sim_new(bool midi);           /* blank board, 65W charger, no load */
void sim_power_on(void);           /* plug in */
void sim_reset(reset_t cause);     /* everything but power is lost */
void sim_run(uint32_t ms);
bool sim_until(bool (*cond)(void), uint32_t ms);
void sim_tap(bool *button);
void sim_dump(void);
void sim_press(bool *button, uint32_t ms);

#define CHECK(x) do { if (!(x)) { \
    fprintf(stderr, "%s:%d: at %ums: failed: %s\n", __FILE__, __LINE__, sim.now, #x); \
    sim_dump(); \
    exit(1); } } while (0)
#define NEAR(v, want, by) CHECK((v) > (want) - (by) && (v) < (want) + (by))
#define TEST(fn) do { fn(); printf("ok  %s\n", #fn); } while (0)

#endif
