#include "pd.h"

#include "i2c.h"

#define HUSB238 0x08
#define REG_STATUS0 0x00
#define REG_STATUS1 0x01
#define REG_SRC_PDO_5V 0x02
#define REG_SELECT 0x08
#define REG_GO 0x09
#define GO_REQUEST 0x01
#define GO_GET_SRC_CAP 0x04

/* The charger may be 5% low (legacy 5V: up to 5.5V), our reading 3.5% out, and
 * the cable may drop 0.75V under load. */
const pd_band_t pd_band[PD_RAILS] = {
    [PD_5V] = { 4600, 3900, 5650 },
    [PD_9V] = { 8330, 7600, 9700 },
    [PD_12V] = { 11100, 10400, 13050 },
};

static const uint16_t current_ma[16] = {
    500, 700, 1000, 1250, 1500, 1750, 2000, 2250,
    2500, 2750, 3000, 3250, 3500, 4000, 4500, 5000,
};
static const uint16_t legacy_ma[4] = { 500, 1500, 2400, 3000 };

static bool any_offer(const pd_t *pd) {
    return pd->offer_ma[PD_5V] || pd->offer_ma[PD_9V] || pd->offer_ma[PD_12V];
}

static bool read_all(pd_t *pd, uint32_t now) {
    uint8_t status0, status1, offer;
    if (!i2c_read(HUSB238, REG_STATUS0, &status0)) return false;
    if (!i2c_read(HUSB238, REG_STATUS1, &status1)) return false;

    /* The offers change rarely, so read one per poll. */
    if (!i2c_read(HUSB238, REG_SRC_PDO_5V + pd->scan, &offer)) return false;
    pd->offer_ma[pd->scan] = offer & 0x80 ? current_ma[offer & 0x0F] : 0;
    bool scanned = ++pd->scan == PD_RAILS;
    if (scanned) pd->scan = 0;

    uint8_t volts = status0 >> 4;
    pd->now = volts <= PD_NOW_12V ? (pd_now_t)volts : PD_NOW_OTHER;

    if (pd->now != PD_NOW_NONE) {
        pd->legacy = false;
        if (any_offer(pd)) {
            if (scanned) pd->known = true;
        } else if (scanned) {
            /* A contract but no list of offers: ask for the list again. */
            i2c_write(HUSB238, REG_GO, GO_GET_SRC_CAP);
        }
    } else if (now >= PD_LEGACY_MS && !any_offer(pd)) {
        pd->legacy = (status1 & 0x44) == 0x44;  /* attached, and 5V present */
        pd->legacy_ma = legacy_ma[status1 & 3];
        pd->known = pd->legacy;
    } else {
        pd->known = false;  /* a PD charger between contracts */
    }
    return true;
}

bool pd_poll(pd_t *pd, uint32_t now) {
    if (now - pd->polled_at < PD_POLL_MS) return false;
    pd->polled_at = now;
    if (read_all(pd, now)) {
        pd->fails = 0;
        pd->lost = false;
        return true;
    }
    if (pd->fails < PD_FAILS_LOST) pd->fails++;
    if (pd->fails == PD_FAILS_LOST) {
        pd->lost = true;
        pd->known = false;
    }
    return false;
}

bool pd_request(pd_rail_t rail) {
    /* The chip would also accept 15, 18 and 20V. This is the only place that
     * writes the selection, and it never can. */
    static const uint8_t select[PD_RAILS] = { 0x10, 0x20, 0x30 };
    if ((unsigned)rail >= PD_RAILS) return false;
    return i2c_write(HUSB238, REG_SELECT, select[rail])
        && i2c_write(HUSB238, REG_GO, GO_REQUEST);
}
