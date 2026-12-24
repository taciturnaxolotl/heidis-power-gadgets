/* The Midi's RAW rail: 9V or 12V straight from the charger.
 * RAW is always off at power-up, and nothing but a press of RAW turns it on. */
#include "midi.h"

#include "button.h"
#include "hal.h"
#include "pd.h"

#define BOOT_HOLD_MS 1000
#define FOREIGN_MV 2500        /* the green LED stops draining RAW near 2V */
#define EMPTY_WAIT_MS 3000     /* for a big capacitor left charged by us */
#define RAMP_MS 75
#define TRIP_MS 5
#define OVER_MS 2
#define OVERLOAD_MV 1000       /* RAW this far below VBUS is in current limit */
#define SAG_MS 100
#define BACKFEED_MS 100
#define ABOVE_MV 200
#define BACKFEED_MV 700
#define PATH_DROP_MV 400
#define RAW_MIN_MA 1000
#define ASK_MS 1000            /* between requests for the picked voltage */
#define ASK_TRIES 3
#define NO_MS 600              /* "can't do that" flicker */

static struct {
    midi_state_t state;
    uint32_t entered;
    pd_rail_t pick;
    uint32_t asked_at;
    uint8_t asks_left;
    uint8_t wrong_contract;
    pd_t pd;
    button_t volts, raw;
    uint16_t vbus, vraw;
    bool pg;                   /* only means something while RAW is on */
    held_t t_trip, t_over, t_sag, t_backfeed, t_foreign;
    uint32_t no_at;
    bool no;
} m;

midi_state_t midi_state(void) { return m.state; }

static void go(midi_state_t state, uint32_t now) {
    hal_out(OUT_RAW, state == ST_RAMP || state == ST_ON);
    hal_out(OUT_LED_ERR, state == ST_TRIPPED);
    m.state = state;
    m.entered = now;
    m.wrong_contract = 0;
    m.t_trip.running = m.t_over.running = m.t_sag.running = false;
    m.t_backfeed.running = m.t_foreign.running = false;
}

static bool offered(pd_rail_t rail) {
    return m.pd.known && m.pd.offer_ma[rail] >= RAW_MIN_MA;
}

static void ask(uint32_t now) {
    pd_request(m.pick);
    m.asked_at = now;
}

static void pick(pd_rail_t rail, uint32_t now) {
    m.pick = rail;
    m.asks_left = ASK_TRIES;
    if (!pd_giving(&m.pd, rail)) {
        m.asks_left--;
        ask(now);
    }
}

static void refuse(uint32_t now) {
    m.no = true;
    m.no_at = now;
}

static bool vbus_good(uint16_t min) {
    return m.vbus >= min && m.vbus <= pd_band[m.pick].max;
}

static bool ready(void) {
    return offered(m.pick) && pd_giving(&m.pd, m.pick) && vbus_good(pd_band[m.pick].idle_min);
}

static void on_volts(uint32_t now) {
    if (m.state == ST_BOOT) return;
    go(ST_OFF, now);
    pd_rail_t other = m.pick == PD_9V ? PD_12V : PD_9V;
    if (offered(other)) pick(other, now);
    else refuse(now);
}

static void on_raw(uint32_t now) {
    switch (m.state) {
    case ST_BOOT:
        break;
    case ST_STARTING:
    case ST_RAMP:
    case ST_ON:
        go(ST_OFF, now);
        break;
    default:
        go(ST_OFF, now);
        if (ready()) go(ST_STARTING, now);
        else refuse(now);
    }
}

static void run_on(bool polled, uint32_t now) {
    /* An output above its source is another supply, or a capacitor as the
     * charger sags. */
    bool above = m.vraw > m.vbus + ABOVE_MV;
    bool good = vbus_good(pd_band[m.pick].loaded_min);
    if (held(&m.t_backfeed, good && m.vraw > m.vbus + BACKFEED_MV, now, BACKFEED_MS)) {
        go(ST_FOREIGN, now);
        return;
    }
    bool wrong = false;
    if (polled) {
        m.wrong_contract = pd_giving(&m.pd, m.pick) ? 0 : m.wrong_contract + 1;
        wrong = m.wrong_contract >= 2;
    }
    /* Power-good stays true in current limit, so look for the voltage drop.
     * The switch only clamps at 13.8V, so too much VBUS is ours to cut off. */
    bool overload = !m.pg || m.vraw + OVERLOAD_MV < m.vbus;
    if (held(&m.t_trip, overload && !above, now, TRIP_MS)
        || held(&m.t_over, m.vbus > pd_band[m.pick].max, now, OVER_MS)
        || held(&m.t_sag, !good, now, SAG_MS)
        || wrong || m.pd.lost)
        go(ST_TRIPPED, now);
}

static void run(bool polled, uint32_t now) {
    uint32_t t = now - m.entered;
    const pd_band_t *band = &pd_band[m.pick];

    switch (m.state) {
    case ST_BOOT:
        if (t >= BOOT_HOLD_MS) go(ST_OFF, now);
        break;

    case ST_OFF:
        if (!m.pd.known || m.pd.legacy) break;
        if (!offered(m.pick)) {
            pd_rail_t other = m.pick == PD_9V ? PD_12V : PD_9V;
            if (offered(other)) pick(other, now);
        } else if (!pd_giving(&m.pd, m.pick) && m.asks_left && now - m.asked_at >= ASK_MS) {
            m.asks_left--;
            ask(now);
        }
        break;

    case ST_STARTING:
        if (!ready()) {
            go(ST_OFF, now);
            refuse(now);
        } else if (m.vraw < FOREIGN_MV) {
            go(ST_RAMP, now);
        } else if (t >= EMPTY_WAIT_MS) {
            go(ST_FOREIGN, now);
        }
        break;

    case ST_RAMP:
        if (m.vraw > band->max) go(ST_FOREIGN, now);
        else if (m.pg && m.vraw + PATH_DROP_MV >= m.vbus) go(ST_ON, now);
        else if (t >= RAMP_MS) go(ST_TRIPPED, now);
        break;

    case ST_ON:
        run_on(polled, now);
        break;

    case ST_TRIPPED:
        break;

    case ST_FOREIGN:
        /* Gone: back to off. RAW still needs a press. */
        if (held(&m.t_foreign, m.vraw < FOREIGN_MV, now, 1000)) go(ST_OFF, now);
        break;
    }
}

static uint8_t lights(uint32_t now) {
    uint8_t lit = 0;
    /* These show what the charger is really giving, not what was asked. */
    if (m.vbus <= pd_band[PD_12V].max) {
        if (pd_giving(&m.pd, PD_12V)) lit = LED_12V;
        else if (pd_giving(&m.pd, PD_9V)) lit = LED_9V;
        else if (pd_giving(&m.pd, PD_5V)) lit = LED_WEAK;
    }

    /* Waiting for the new voltage, or for RAW to empty: blink. */
    bool changing = m.state == ST_STARTING
                 || (m.state == ST_OFF && offered(m.pick) && !pd_giving(&m.pd, m.pick) && m.asks_left);
    if (changing && now % 400 >= 200) lit = 0;

    /* "Can't do that": a quick flicker. */
    if (m.no) {
        uint32_t since = now - m.no_at;
        if (since >= NO_MS) m.no = false;
        else if (since / 100 % 2 == 0) lit = 0;
    }
    return lit;
}

void board_init(reset_t reset) {
    (void)reset;
    m = (__typeof__(m)){ .pick = PD_9V, .asks_left = ASK_TRIES };
    go(ST_BOOT, 0);
}

void board_tick(uint32_t now) {
    m.vbus = hal_mv(ADC_VBUS);
    m.vraw = hal_mv(ADC_OUT);
    m.pg = hal_in(IN_PG_RAW);
    bool polled = pd_poll(&m.pd, now);

    if (button_poll(&m.volts, hal_in(IN_BTN_A), now) == BTN_PRESS) on_volts(now);
    if (button_poll(&m.raw, hal_in(IN_BTN_B), now) == BTN_PRESS) on_raw(now);
    run(polled, now);

    if (m.state == ST_FOREIGN) {  /* red double-blink, like the Mini */
        uint32_t phase = (now - m.entered) % 1000;
        hal_out(OUT_LED_ERR, phase < 100 || (phase >= 200 && phase < 300));
    }
    hal_leds(lights(now));
}
