/* HUSB238 USB-C PD sink. */
#ifndef PD_H
#define PD_H

#include "timing.h"

typedef enum { PD_5V, PD_9V, PD_12V, PD_RAILS } pd_rail_t;

/* What the charger is giving right now. */
typedef enum { PD_NOW_NONE, PD_NOW_5V, PD_NOW_9V, PD_NOW_12V, PD_NOW_OTHER } pd_now_t;

typedef struct {
    pd_now_t now;
    uint16_t offer_ma[PD_RAILS];  /* 0 when the charger does not offer it */
    uint16_t legacy_ma;
    bool legacy;     /* attached, but no PD contract after PD_LEGACY_MS */
    bool known;      /* the fields above mean something */
    bool lost;       /* the chip has stopped answering */
    uint8_t fails;
    uint8_t scan;
    uint32_t polled_at;
} pd_t;

#define PD_POLL_MS 20
#define PD_LEGACY_MS 2000
#define PD_FAILS_LOST 5

/* Call every tick. True when `now` was just refreshed. */
bool pd_poll(pd_t *pd, uint32_t now);

/* Ask the charger for a rail. Only 5V, 9V and 12V can be asked for. */
bool pd_request(pd_rail_t rail);

static inline bool pd_giving(const pd_t *pd, pd_rail_t rail) {
    if (pd->legacy && rail == PD_5V) return true;
    return pd->now == (pd_now_t)(PD_NOW_5V + rail);
}

/* Lowest and highest believable VBUS: `idle` before the output turns on,
 * `loaded` once cable drop has to be allowed for. */
typedef struct { uint16_t idle_min, loaded_min, max; } pd_band_t;
extern const pd_band_t pd_band[PD_RAILS];

#endif
