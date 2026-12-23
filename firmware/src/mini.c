/* The Mini: one output, 3V3, 5V, 9V or 12V, picked with one button.
 * docs/spec.md section 2 is the reference for the numbers and the order. */
#include "mini.h"

#include "button.h"
#include "hal.h"
#include "pd.h"
#include "settings.h"

#define BOOT_HOLD_MS 1000
#define APPLY_MS 1000          /* no taps for this long applies the choice */
#define OFF_WAIT_MS 2          /* at least 1ms, whatever the tick phase */
#define EMPTY_MV 1000
#define DISCHARGE_MAX_MV 14000
#define DISCHARGE_MS 200
#define REBOUND_MS 10
#define SOURCE_MS 3000         /* PD and legacy detection are done by then */
#define NEGOTIATE_MS 500
#define RAMP_MS 75
#define BUCK_MS 50
#define PG_LOW_MS 5
#define SAG_MS 100
#define OUT_3V3_BAD_MS 10
#define BACKFEED_MS 100        /* long enough for a contract change to show */
#define DRAIN_MS 800
#define ABOVE_MV 200
#define BACKFEED_MV 700        /* output this far above its own source */
#define PATH_DROP_MV 400       /* 180mV across the switches at 2A, and noise */
#define OUT_3V3_MIN 3000
#define OUT_3V3_MAX 3600
#define OVLO_MV 12950
#define OVLO_CLEAR_MS 100
#define FOREIGN_GONE_MS 1000
#define STABLE_MS 60000
#define RETRIES 3

#define RAW_MIN_MA 1000        /* less than this and the rail is skipped */
#define OUT_3V3_MA 2000        /* 3V3 has to manage its full rating */
#define BUCK_ETA_PCT 90
#define INTERNAL_MW 140

/* The retry count has to outlive a watchdog reset. */
#define RETRY_MAGIC 0x5AFE
static NOINIT struct { uint16_t magic; uint8_t count, check; } retry;

static struct {
    mini_state_t state;
    uint32_t entered;
    mini_fault_t fault;

    settings_t saved;
    bool chosen;               /* `saved` holds a real choice */
    rail_t cursor;
    pd_rail_t source;          /* what the charger was asked for */
    bool charged;              /* our own output may still be on VOUT */
    uint8_t wrong_contract;
    uint16_t bus_peak;         /* highest voltage the input capacitors may hold */

    pd_t pd;
    button_t button;
    uint16_t vbus, vout, vbuck;
    bool pg_input, pg_raw;
    held_t t_pg, t_sag, t_out, t_backfeed, t_input, t_clear;

    uint32_t flash_at;         /* lock and unlock acknowledgement */
    uint8_t flash;
} m;

mini_state_t mini_state(void) { return m.state; }
mini_fault_t mini_fault(void) { return m.fault; }

static void go(mini_state_t state, uint32_t now) {
    m.state = state;
    m.entered = now;
    m.wrong_contract = 0;
    m.t_pg.running = m.t_sag.running = m.t_out.running = false;
    m.t_backfeed.running = m.t_input.running = m.t_clear.running = false;
}

static void outputs_off(void) {
    hal_out(OUT_RAW, false);
    hal_out(OUT_3V3SW, false);
    hal_out(OUT_BUCK, false);
    hal_out(OUT_DISCHARGE, false);
}

/* Something else is powering the output. Stay off, and don't try to drain it. */
static void foreign(uint32_t now) {
    outputs_off();
    m.charged = false;
    go(ST_FOREIGN, now);
}

/* ---- retries ---- */

static uint8_t retry_count(void) {
    bool good = retry.magic == RETRY_MAGIC && (retry.count ^ retry.check) == 0xFF;
    return good ? retry.count : 0;
}

static void retry_set(uint8_t count) {
    retry.magic = RETRY_MAGIC;
    retry.count = count;
    retry.check = (uint8_t)~count;
}

static void fault(mini_fault_t cause, uint32_t now) {
    outputs_off();
    m.fault = cause;
    uint8_t count = retry_count();
    if (count <= RETRIES) retry_set(++count);
    go(cause == FAULT_DISCHARGE || count > RETRIES ? ST_LATCHED : ST_BACKOFF, now);
}

static uint32_t backoff_ms(void) {
    uint8_t count = retry_count();
    return count <= 1 ? 100 : count == 2 ? 1000 : 5000;
}

/* ---- what the charger can do ---- */

static bool enough_for_3v3(uint16_t mv, uint16_t ma) {
    uint32_t in_mw = (uint32_t)mv * 95 / 100 * ma / 1000;
    uint32_t out_mw = in_mw * BUCK_ETA_PCT / 100;
    return out_mw >= INTERNAL_MW + (uint32_t)OUT_3V3_MA * 33 / 10;
}

/* Which charger voltage feeds this rail? False if none will do. */
static bool source_for(rail_t rail, pd_rail_t *source) {
    static const uint16_t mv[PD_RAILS] = { 5000, 9000, 12000 };
    if (!m.pd.known) return false;

    if (rail != RAIL_3V3) {
        *source = (pd_rail_t)(rail - RAIL_5V);
        if (m.pd.legacy) return rail == RAIL_5V;
        return m.pd.offer_ma[*source] >= RAW_MIN_MA;
    }
    if (m.pd.legacy) {
        *source = PD_5V;
        return enough_for_3v3(mv[PD_5V], m.pd.legacy_ma);
    }
    /* Lowest first: the regulator runs cooler. */
    for (int i = PD_5V; i < PD_RAILS; i++) {
        if (!enough_for_3v3(mv[i], m.pd.offer_ma[i])) continue;
        *source = (pd_rail_t)i;
        return true;
    }
    return false;
}

static rail_t next_rail(rail_t from) {
    pd_rail_t unused;
    for (int i = 1; i < RAILS; i++) {
        rail_t rail = (rail_t)((from + i) % RAILS);
        if (!m.pd.known || source_for(rail, &unused)) return rail;
    }
    return from;
}

/* ---- button ---- */

static void acknowledge(uint8_t flashes, uint32_t now) {
    m.flash = flashes;
    m.flash_at = now;
}

static void on_tap(uint32_t now) {
    pd_rail_t unused;
    if (m.state == ST_LATCHED || m.state == ST_BOOT) return;
    if (m.saved.lock) {
        acknowledge(3, now);
        return;
    }
    if (m.state == ST_CHOOSING) {
        m.cursor = next_rail(m.cursor);
    } else {
        /* The first tap only turns the output off and shows the choice, so a
         * bumped button cannot send a new voltage to the circuit. */
        outputs_off();
        m.cursor = m.saved.voltage;
        if (m.pd.known && !source_for(m.cursor, &unused)) m.cursor = next_rail(m.cursor);
    }
    go(ST_CHOOSING, now);
}

static void on_long_press(uint32_t now) {
    if (m.state == ST_BOOT) return;
    if (m.state == ST_LATCHED) {
        retry_set(0);
        m.fault = FAULT_NONE;
        go(m.chosen ? ST_OFF_WAIT : ST_PICK, now);
        return;
    }
    if (!m.chosen) return;
    settings_t next = m.saved;
    next.lock = !next.lock;
    if (!settings_save(&next)) return;
    m.saved = next;
    acknowledge(next.lock ? 3 : 1, now);
}

/* ---- running ---- */

static bool in_band(uint16_t mv, uint16_t lo, uint16_t hi) {
    return mv >= lo && mv <= hi;
}

/* Trouble on the input side. True if it changed the state. */
static bool input_trouble(uint32_t now) {
    if (!held(&m.t_pg, !m.pg_input, now, PG_LOW_MS)) return false;
    if (m.vbus > OVLO_MV) {
        /* The hardware has already opened the switch. 5V clears it. */
        outputs_off();
        pd_request(PD_5V);
        go(ST_OVLO, now);
    } else {
        fault(FAULT_OVERLOAD, now);
    }
    return true;
}

static void run_on(bool polled, uint32_t now) {
    const pd_band_t *band = &pd_band[m.source];
    bool is_3v3 = m.saved.voltage == RAIL_3V3;
    uint16_t own = is_3v3 ? m.vbuck : m.vbus;

    if (input_trouble(now)) return;

    /* An output above its source also takes power-good away. That is another
     * supply, or our own capacitor as the charger sags, and not an overload. */
    bool above = m.vout > own + ABOVE_MV;
    bool backfed = m.vout > own + BACKFEED_MV && (is_3v3 || m.vbus >= band->loaded_min);
    if (held(&m.t_backfeed, backfed, now, BACKFEED_MS)) {
        foreign(now);
        return;
    }
    if (!is_3v3 && held(&m.t_input, !m.pg_raw && !above, now, PG_LOW_MS)) {
        fault(FAULT_OVERLOAD, now);
        return;
    }
    bool bad_3v3 = is_3v3 && !in_band(m.vout, OUT_3V3_MIN, OUT_3V3_MAX);
    if (held(&m.t_out, bad_3v3 && !above, now, OUT_3V3_BAD_MS)) {
        fault(FAULT_OVERLOAD, now);
        return;
    }
    if (held(&m.t_sag, !in_band(m.vbus, band->loaded_min, band->max), now, SAG_MS)) {
        fault(FAULT_SAG, now);
        return;
    }
    if (m.pd.lost) {
        fault(FAULT_PD_CHIP, now);
        return;
    }
    if (polled) {
        m.wrong_contract = pd_giving(&m.pd, m.source) ? 0 : m.wrong_contract + 1;
        if (m.wrong_contract == 2) {
            fault(FAULT_CONTRACT, now);
            return;
        }
    }
    if (now - m.entered >= STABLE_MS && retry_count()) {
        retry_set(0);
        m.fault = FAULT_NONE;
    }
}

static void run(bool polled, uint32_t now) {
    uint32_t t = now - m.entered;
    const pd_band_t *band = &pd_band[m.source];
    pd_rail_t source;

    switch (m.state) {
    case ST_BOOT:
        if (t < BOOT_HOLD_MS) break;
        if (retry_count() > RETRIES) go(ST_LATCHED, now);
        else go(m.chosen ? ST_OFF_WAIT : ST_PICK, now);
        break;

    case ST_PICK:
    case ST_LATCHED:
        break;

    case ST_CHOOSING:
        if (m.button.down) m.entered = now;
        else if (t >= APPLY_MS) {
            if (!m.chosen || m.saved.voltage != m.cursor) {
                m.saved.voltage = (uint8_t)m.cursor;
                m.chosen = true;
                settings_save(&m.saved);
            }
            go(ST_OFF_WAIT, now);
        }
        break;

    case ST_OFF_WAIT:
        outputs_off();
        if (t < OFF_WAIT_MS) break;
        if (m.vout > DISCHARGE_MAX_MV || (!m.charged && m.vout > EMPTY_MV)) {
            foreign(now);
            break;
        }
        hal_out(OUT_DISCHARGE, true);
        go(ST_DISCHARGE, now);
        break;

    case ST_DISCHARGE:
        if (m.vout < EMPTY_MV) {
            hal_out(OUT_DISCHARGE, false);
            go(ST_REBOUND, now);
        } else if (t >= DISCHARGE_MS) {
            fault(FAULT_DISCHARGE, now);
        }
        break;

    case ST_REBOUND:
        if (m.vout >= EMPTY_MV) {
            foreign(now);
        } else if (t >= REBOUND_MS) {
            m.charged = false;
            go(ST_SOURCE, now);
        }
        break;

    case ST_SOURCE:
        if (m.pd.lost) {
            fault(FAULT_PD_CHIP, now);
        } else if (!m.pd.known) {
            if (t >= SOURCE_MS) go(ST_UNAVAILABLE, now);
        } else if (!source_for(m.saved.voltage, &source)) {
            go(ST_UNAVAILABLE, now);
        } else {
            m.source = source;
            if (!pd_giving(&m.pd, source)) pd_request(source);
            go(ST_NEGOTIATE, now);
        }
        break;

    case ST_NEGOTIATE:
        /* The status register decides, not the chip's response code. */
        if (pd_giving(&m.pd, m.source) && m.pg_input
            && in_band(m.vbus, band->idle_min, band->max)) {
            if (!held(&m.t_input, true, now, 2 * PD_POLL_MS)) break;
            if (m.vout >= EMPTY_MV) {
                foreign(now);
                break;
            }
            if (m.saved.voltage == RAIL_3V3) {
                m.charged = true;
                hal_out(OUT_BUCK, true);
                go(ST_BUCK, now);
            } else if (m.bus_peak > band->max) {
                hal_out(OUT_BUCK, true);
                go(ST_DRAIN, now);
            } else {
                m.charged = true;
                hal_out(OUT_RAW, true);
                go(ST_RAW_RAMP, now);
            }
        } else {
            m.t_input.running = false;
            if (m.vbus > OVLO_MV && input_trouble(now)) break;
            if (t >= NEGOTIATE_MS)
                fault(m.pg_input ? FAULT_CONTRACT : FAULT_OVERLOAD, now);
        }
        break;

    case ST_DRAIN:
        /* The input switch blocks reverse current, so after a step down from
         * 12V its 22uF still holds 12V. Run the regulator to use that up, or
         * it would all arrive on a 5V output. */
        if (input_trouble(now)) break;
        if (t < DRAIN_MS) break;
        hal_out(OUT_BUCK, false);
        m.bus_peak = m.vbus;
        go(ST_NEGOTIATE, now);
        break;

    case ST_RAW_RAMP:
        if (input_trouble(now)) break;
        if (m.vout > band->max) {
            fault(FAULT_OVERVOLTAGE, now);
            break;
        }
        if (m.pg_raw && m.vout + PATH_DROP_MV >= m.vbus)
            go(ST_ON, now);
        else if (t >= RAMP_MS)
            fault(FAULT_OVERLOAD, now);
        break;

    case ST_BUCK:
        if (input_trouble(now)) break;
        if (in_band(m.vbuck, OUT_3V3_MIN, OUT_3V3_MAX)) {
            if (!held(&m.t_out, true, now, 2)) break;
            hal_out(OUT_3V3SW, true);
            go(ST_3V3_RAMP, now);
        } else {
            m.t_out.running = false;
            if (t >= BUCK_MS) fault(FAULT_BUCK, now);
        }
        break;

    case ST_3V3_RAMP:
        if (input_trouble(now)) break;
        if (in_band(m.vout, OUT_3V3_MIN, OUT_3V3_MAX)) go(ST_ON, now);
        else if (t >= RAMP_MS) fault(FAULT_OVERLOAD, now);
        break;

    case ST_ON:
        run_on(polled, now);
        break;

    case ST_UNAVAILABLE:
        if (source_for(m.saved.voltage, &source)) go(ST_OFF_WAIT, now);
        break;

    case ST_FOREIGN:
        if (!held(&m.t_clear, m.vout < EMPTY_MV, now, FOREIGN_GONE_MS)) break;
        go(m.chosen ? ST_OFF_WAIT : ST_PICK, now);
        break;

    case ST_OVLO: {
        bool clear = m.pg_input && m.vbus <= pd_band[PD_5V].max;
        if (held(&m.t_clear, clear, now, OVLO_CLEAR_MS)) go(ST_OFF_WAIT, now);
        else if (polled && t % 1024 < PD_POLL_MS) pd_request(PD_5V);
        break;
    }

    case ST_BACKOFF:
        if (t >= backoff_ms()) go(ST_OFF_WAIT, now);
        break;
    }
}

/* ---- lights ---- */

static uint8_t lights(uint32_t now) {
    uint32_t t = now - m.entered;
    uint8_t amber = LED_RAIL(m.state == ST_CHOOSING ? m.cursor : (rail_t)m.saved.voltage);
    bool blink = (m.state == ST_CHOOSING ? t : now) % 400 < 200;

    /* Locked: three quick winks. Unlocked: one long one. */
    if (m.flash) {
        uint32_t since = now - m.flash_at;
        uint32_t wink = m.flash == 1 ? 600 : 100;
        if (since >= 2 * wink * m.flash) m.flash = 0;
        else return since / wink % 2 ? amber : 0;
    }

    switch (m.state) {
    case ST_PICK:
        return LED_RAIL(now / 250 % RAILS);  /* a slow chase: pick one */
    case ST_BOOT:
        return m.chosen && blink ? amber : 0;
    case ST_ON:
        return amber;
    case ST_UNAVAILABLE:
        return LED_RED | (blink ? amber : 0);
    case ST_FOREIGN: {
        uint32_t phase = t % 1000;
        return phase < 100 || (phase >= 200 && phase < 300) ? LED_RED : 0;
    }
    case ST_OVLO:
        return LED_RED;
    case ST_BACKOFF:
    case ST_LATCHED: {
        /* The rail went away, or something tripped? */
        bool gone = m.fault == FAULT_CONTRACT || m.fault == FAULT_SAG;
        return LED_RED | (gone ? amber : 0);
    }
    default:
        return blink ? amber : 0;
    }
}

/* ---- */

void board_init(reset_t reset) {
    m = (__typeof__(m)){ .saved = { .voltage = RAIL_5V } };
    outputs_off();
    m.chosen = settings_load(&m.saved);
    if (reset == RESET_POWER) retry_set(0);
    if (reset == RESET_WATCHDOG) {
        m.fault = FAULT_HANG;
        if (retry_count() <= RETRIES) retry_set(retry_count() + 1);
    }
    go(ST_BOOT, 0);
}

void board_tick(uint32_t now) {
    m.vbus = hal_mv(ADC_VBUS);
    if (m.vbus > m.bus_peak) m.bus_peak = m.vbus;
    m.vout = hal_mv(ADC_OUT);
    m.vbuck = hal_mv(ADC_BUCK);
    m.pg_input = hal_in(IN_PG_INPUT);
    m.pg_raw = hal_in(IN_PG_RAW);
    bool polled = pd_poll(&m.pd, now);

    switch (button_poll(&m.button, hal_in(IN_BTN_A), now)) {
    case BTN_TAP: on_tap(now); break;
    case BTN_LONG: on_long_press(now); break;
    default: break;
    }
    run(polled, now);
    hal_leds(lights(now));
}
