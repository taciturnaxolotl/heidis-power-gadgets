#include "sim.h"

#include <math.h>
#include <string.h>

sim_t sim;

static double target_v;          /* where the charger is heading */
static uint32_t change_at;       /* pending contract change, 0 for none */
static uint8_t change_to;
static uint8_t select_reg;
static double overload_ms;

static const double volts[4] = { 5, 5, 9, 12 };

/* ---- HUSB238 registers ---- */

static bool is_legacy(void) {
    return !sim.offer_ma[0] && !sim.offer_ma[1] && !sim.offer_ma[2];
}

static uint8_t current_code(uint16_t ma) {
    static const uint16_t table[16] = { 500, 700, 1000, 1250, 1500, 1750, 2000, 2250,
                                        2500, 2750, 3000, 3250, 3500, 4000, 4500, 5000 };
    uint8_t code = 0;
    for (uint8_t i = 0; i < 16; i++) if (table[i] <= ma) code = i;
    return code;
}

static uint8_t reg_read(uint8_t reg) {
    switch (reg) {
    case 0x00:
        if (!sim.contract) return 0;
        return (uint8_t)(sim.contract << 4 | current_code(sim.offer_ma[sim.contract - 1]));
    case 0x01:
        return (uint8_t)(0x40 | (is_legacy() ? 0x04 | sim.legacy_code : 0x08));
    case 0x02: case 0x03: case 0x04: {
        uint16_t ma = sim.offer_ma[reg - 2];
        return ma ? 0x80 | current_code(ma) : 0;
    }
    default: return 0;
    }
}

static void reg_write(uint8_t reg, uint8_t value) {
    if (reg == 0x08) {
        /* The one register that could put 20V on the board. */
        CHECK(value == 0x10 || value == 0x20 || value == 0x30);
        select_reg = value >> 4;
    }
    if (reg == 0x09) {
        CHECK(value == 0x01 || value == 0x04);
        if (value != 1 || is_legacy() || sim.deaf) return;
        sim.requests++;
        change_to = select_reg;
        while (change_to > 1 && !sim.offer_ma[change_to - 1]) change_to--;
        change_at = sim.now + 60;
    }
}

/* ---- I2C slave, driven by the two lines ---- */

static struct {
    bool sda, scl, slave_low;
    int bit, byte;
    uint8_t shift, reg, out;
    bool selected, reading;
} bus;

static bool line_sda(void) { return bus.sda && !bus.slave_low; }

void hal_sda(bool high) {
    bool before = line_sda();
    bus.sda = high;
    if (!bus.scl || before == line_sda()) return;
    if (before) {                         /* start */
        bus.bit = bus.byte = 0;
        bus.selected = bus.reading = false;
    } else {                              /* stop */
        bus.selected = false;
        bus.bit = bus.byte = 0;
    }
}

static void slave_byte(void) {
    if (bus.byte == 0) {
        bus.selected = bus.shift >> 1 == 0x08 && !sim.i2c_dead;
        bus.reading = bus.shift & 1;
        if (bus.selected && bus.reading) bus.out = reg_read(bus.reg);
    } else if (bus.selected && !bus.reading) {
        if (bus.byte == 1) bus.reg = bus.shift;
        else reg_write(bus.reg, bus.shift);
    }
}

void hal_scl(bool high) {
    if (high == bus.scl) return;
    bus.scl = high;
    bool sending = bus.selected && bus.reading && bus.byte > 0;
    if (high) {
        if (bus.bit < 8) bus.shift = (uint8_t)(bus.shift << 1 | line_sda());
        bus.bit++;
        return;
    }
    if (bus.bit == 8) {
        if (!sending) slave_byte();
        bus.slave_low = bus.selected && !sending;  /* acknowledge */
    } else if (bus.bit == 9) {
        bus.bit = 0;
        bus.byte++;
        bus.slave_low = false;
        sending = bus.selected && bus.reading;
        if (sending && bus.byte > 1) bus.selected = sending = false;
    }
    if (sending && bus.byte > 0 && bus.bit < 8)
        bus.slave_low = !(bus.out >> (7 - bus.bit) & 1);
}

bool hal_sda_read(void) { return line_sda(); }
bool hal_scl_read(void) { return bus.scl; }
void hal_i2c_delay(void) {}

/* ---- pins ---- */

uint16_t hal_mv(uint8_t channel) {
    double v = channel == ADC_VBUS ? sim.vbus : channel == ADC_OUT ? sim.vout : sim.vbuck;
    double full = channel == ADC_BUCK ? 9.77 : 22.75;
    double noise = (rand() % 3 - 1) * full / 1023 / 2;
    v = fmin(fmax(v + noise, 0), full);
    return (uint16_t)(v * 1000);
}

static void check_outputs(void) {
    CHECK(!(sim.out[OUT_RAW] && sim.out[OUT_3V3SW]));
    CHECK(!(sim.out[OUT_DISCHARGE] && (sim.out[OUT_RAW] || sim.out[OUT_3V3SW])));
}

void hal_out(uint8_t pin, bool on) {
    bool rising = on && !sim.out[pin];
    sim.out[pin] = on;
    if (!rising) return;
    check_outputs();
    if (pin == OUT_DISCHARGE) CHECK(sim.vout < 14.1);
    if (pin == OUT_RAW || pin == OUT_3V3SW) {
        sim.enables++;
        CHECK(sim.vout < (sim.midi ? 2.6 : 1.1));  /* never onto a live output */
    }
    if (pin == OUT_RAW) {
        CHECK(sim.vbus < 13);
        CHECK(!change_at);  /* never while the charger is changing voltage */
    }
}

static bool overloaded(void) { return overload_ms > 8; }

static bool backfed(void) {
    return sim.vout > (sim.midi ? sim.vbus : sim.vbus_sw) + 0.1;
}

bool hal_in(uint8_t pin) {
    switch (pin) {
    case IN_BTN_A: return sim.btn_a;
    case IN_BTN_B: return sim.btn_b;
    case IN_PG_INPUT: return sim.vbus > 3 && sim.vbus < 13.5;
    default:
        if (sim.midi) return !sim.out[OUT_FLT_HOLD] && !overloaded() && !(sim.out[OUT_RAW] && backfed());
        return sim.out[OUT_RAW] && !overloaded() && !backfed();
    }
}

void hal_leds(uint8_t mask) { sim.leds = mask; }

/* ---- flash ---- */

static bool flash_spend(void) {
    if (sim.flash_cut) return false;
    if (sim.flash_budget && --sim.flash_budget == 0) {
        sim.flash_cut = true;
        return true;  /* this one is torn */
    }
    return true;
}

uint16_t hal_flash_read(uint8_t offset) {
    CHECK(offset % 2 == 0 && offset < sizeof sim.flash);
    return (uint16_t)(sim.flash[offset] | sim.flash[offset + 1] << 8);
}

void hal_flash_write(uint8_t offset, uint16_t value) {
    CHECK(offset % 2 == 0 && offset < sizeof sim.flash);
    CHECK(!sim.low_vdd);
    if (!sim.flash_cut) CHECK(hal_flash_read(offset) == 0xFFFF);
    if (!flash_spend()) return;
    uint16_t keep = sim.flash_cut ? (uint16_t)rand() : 0;  /* some bits not done */
    value |= keep;
    sim.flash[offset] = (uint8_t)value;
    sim.flash[offset + 1] = (uint8_t)(value >> 8);
}

void hal_flash_erase(uint8_t page) {
    CHECK(page < FLASH_PAGES);
    CHECK(!sim.low_vdd);
    if (!flash_spend()) return;
    for (int i = 0; i < FLASH_PAGE; i++)
        sim.flash[page * FLASH_PAGE + i] |= sim.flash_cut ? (uint8_t)rand() : 0xFF;
}

bool hal_flash_ready(void) { return !sim.low_vdd; }

/* ---- physics, 0.1ms steps ---- */

static double toward(double v, double to, double step) {
    return v < to ? fmin(v + step, to) : fmax(v - step, to);
}

static void physics(void) {
    const double dt = 1e-4;

    if (change_at && sim.now >= change_at) {
        sim.contract = change_to;
        target_v = volts[change_to];
        if (fabs(sim.vbus + sim.droop - target_v) < 0.1) change_at = 0;
    }
    double charger = sim.stuck_v > 0 ? sim.stuck_v : target_v;
    sim.vbus = toward(sim.vbus, charger - sim.droop, 0.005);

    /* The input switch only passes current one way, onto 22uF. */
    if (sim.vbus < 13.5 && sim.vbus > sim.vbus_sw) sim.vbus_sw = toward(sim.vbus_sw, sim.vbus, 0.02);
    double bus_v = sim.midi ? sim.vbus : sim.vbus_sw;

    /* The regulator uses about 2.5mW with nothing connected. */
    if (sim.out[OUT_BUCK] && sim.vbus_sw > 4.5) {
        sim.vbuck = toward(sim.vbuck, 3.35, 0.1);
        double joules = 0.5 * 22e-6 * sim.vbus_sw * sim.vbus_sw - 2.5e-3 * dt;
        sim.vbus_sw = fmax(sqrt(fmax(joules, 0) / (0.5 * 22e-6)), fmin(sim.vbus, sim.vbus_sw));
    } else {
        sim.vbuck *= 1 - dt / 0.44;
    }

    /* The eFuses: soft start, one way, 2.5A (Midi 1A). */
    double source = sim.out[OUT_RAW] ? bus_v : sim.out[OUT_3V3SW] ? sim.vbuck : 0;
    double farads = fmax(sim.cap_uf, 1) * 1e-6;
    double limit = sim.midi ? 1.0 : 2.5;
    double amps_out = sim.vout > 0.3 ? sim.load_a : 0;
    if (sim.midi && sim.vout > 2) amps_out += (sim.vout - 2) / 3300;  /* green LED */
    double siemens = 1.0 / 38600;
    if (sim.load_ohm > 0) siemens += 1 / sim.load_ohm;
    if (sim.out[OUT_DISCHARGE]) siemens += 1.0 / 150;

    /* Solved implicitly, so a dead short stays stable. */
    double grow = 1 + siemens * dt / farads, amps = 0;
    if (source > 0 && source > sim.vout - 0.01) {
        double want = fmin(sim.vout + 0.061, source);
        amps = (want * grow - sim.vout) * farads / dt + amps_out;
        bool full = amps >= limit;
        amps = fmax(fmin(amps, limit), 0);
        overload_ms = full ? overload_ms + 0.1 : 0;
        if (sim.out[OUT_RAW] && !sim.midi && sim.vbus_sw > sim.vbus)
            sim.vbus_sw = fmax(sim.vbus, sim.vbus_sw - amps * dt / 22e-6);
    } else if (!source) {
        overload_ms = 0;
    }
    sim.vout = fmax((sim.vout + (amps - amps_out) * dt / farads) / grow, 0);
    if (sim.foreign_v > sim.vout || (sim.foreign_v > 0 && source <= sim.foreign_v))
        sim.vout = sim.foreign_v;
    if (sim.vout > sim.vout_peak) sim.vout_peak = sim.vout;
}

/* ---- running ---- */

void sim_new(bool midi) {
    uint32_t now = 0;
    sim = (sim_t){ .offer_ma = { 3000, 3000, 3000 }, .cap_uf = 10, .midi = midi, .now = now };
    memset(sim.flash, 0xFF, sizeof sim.flash);
}

void sim_reset(reset_t cause) {
    memset(sim.out, 0, sizeof sim.out);
    memset(&bus, 0, sizeof bus);
    bus.sda = bus.scl = true;
    sim.now = 0;
    change_at = 0;
    sim.flash_cut = false;
    sim.flash_budget = 0;
    board_init(cause);
}

void sim_power_on(void) {
    sim.vbus = sim.vbus_sw = 5 - sim.droop;
    sim.vbuck = 0;
    if (!sim.foreign_v) sim.vout = 0;
    /* The Mini's resistor asks for 5V, the Midi's for 9V or the next lower. */
    sim.contract = is_legacy() ? 0 : sim.midi && sim.offer_ma[1] ? 2 : 1;
    target_v = volts[sim.contract];
    sim_reset(RESET_POWER);
}

void sim_run(uint32_t ms) {
    while (ms--) {
        for (int i = 0; i < 10; i++) physics();
        sim.now++;
        board_tick(sim.now);
        check_outputs();
    }
}

bool sim_until(bool (*cond)(void), uint32_t ms) {
    while (ms--) {
        if (cond()) return true;
        sim_run(1);
    }
    return cond();
}

void sim_press(bool *button, uint32_t ms) {
    *button = true;
    sim_run(ms);
    *button = false;
    sim_run(50);
}

void sim_tap(bool *button) { sim_press(button, 80); }

void sim_dump(void) {
    fprintf(stderr, "  vbus %.2f, behind the switch %.2f, buck %.2f, out %.2f (peak %.2f)\n"
            "  contract %d, outputs %d%d%d%d%d, lights %02x, switched on %d times\n",
            sim.vbus, sim.vbus_sw, sim.vbuck, sim.vout, sim.vout_peak, sim.contract,
            sim.out[0], sim.out[1], sim.out[2], sim.out[3], sim.out[4], sim.leds, sim.enables);
}
