#include <string.h>

#include "midi.h"
#include "sim.h"

static bool on(void) { return midi_state() == ST_ON; }
static bool off(void) { return midi_state() == ST_OFF; }
static bool tripped(void) { return midi_state() == ST_TRIPPED; }
static bool is_foreign(void) { return midi_state() == ST_FOREIGN; }

static void comes_on(uint32_t ms) {
    CHECK(sim_until(on, ms));
    sim_run(20);
    CHECK(on());
}

static void volts(void) { sim_tap(&sim.btn_a); }
static void raw(void) { sim_tap(&sim.btn_b); }

static void plugged_in(void) {
    sim_new(true);
    sim_power_on();
    sim_run(2500);
}

static void running(void) {
    plugged_in();
    raw();
    comes_on(1000);
}

static void raw_is_off_at_power_up(void) {
    plugged_in();
    sim_run(20000);
    CHECK(sim.enables == 0 && off() && sim.leds == LED_9V);
}

static void raw_button_toggles(void) {
    running();
    NEAR(sim.vout, 9, 0.3);
    raw();
    CHECK(off() && !sim.out[OUT_RAW]);
    raw();
    comes_on(4000);
}

static void volts_turns_raw_off_first(void) {
    running();
    sim.btn_a = true;
    sim_run(30);
    CHECK(!sim.out[OUT_RAW]);  /* on the way down, not on release */
    sim.btn_a = false;
    sim_run(5000);
    CHECK(sim.enables == 1 && sim.leds == LED_12V);
    raw();
    comes_on(4000);
    NEAR(sim.vout, 12, 0.3);
    volts();
    sim_run(1000);
    CHECK(off() && sim.leds == LED_9V);
}

static void charger_without_12v(void) {
    sim_new(true);
    sim.offer_ma[2] = 0;
    sim_power_on();
    sim_run(2500);
    volts();
    sim_run(2000);
    CHECK(off() && sim.leds == LED_9V && sim.contract == 2);
    raw();
    comes_on(1000);
}

static void charger_with_only_12v(void) {
    sim_new(true);
    sim.offer_ma[1] = 0;
    sim_power_on();
    sim_run(3000);
    CHECK(sim.leds == LED_12V);
}

static void weak_chargers_never_give_raw(void) {
    for (int legacy = 0; legacy < 2; legacy++) {
        sim_new(true);
        memset(sim.offer_ma, 0, sizeof sim.offer_ma);
        if (!legacy) sim.offer_ma[0] = 3000;
        sim_power_on();
        sim_run(3000);
        CHECK(sim.leds == LED_WEAK);
        raw(); volts(); raw();
        sim_run(3000);
        CHECK(sim.enables == 0 && off() && sim.leds == LED_WEAK);
    }
}

static void short_trips_and_stays_off(void) {
    running();
    sim.load_ohm = 0.1;
    sim_run(100);
    CHECK(tripped() && sim.out[OUT_LED_ERR]);  /* red stays lit */
    sim_run(60000);
    CHECK(sim.enables == 1);
    raw();
    sim_run(200);
    CHECK(tripped() && sim.enables == 2);
    sim.load_ohm = 0;
    raw();
    comes_on(1000);
    CHECK(!sim.out[OUT_LED_ERR]);
}

static void supply_on_raw_blocks_it(void) {
    static const double supply[] = { 3.3, 5, 9, 12, 20 };
    for (int i = 0; i < 5; i++) {
        plugged_in();
        sim.foreign_v = supply[i];
        raw();
        CHECK(sim_until(is_foreign, 5000));
        sim_run(3000);
        CHECK(sim.enables == 0);
        sim.foreign_v = 0;
        sim_run(30000);
        CHECK(off() && sim.enables == 0);
    }
}

static void supply_connected_while_on(void) {
    running();
    sim.foreign_v = 20;
    sim_run(200);
    CHECK(is_foreign() && !sim.out[OUT_RAW]);
}

static void big_capacitor_can_be_switched_back_on(void) {
    running();
    sim.cap_uf = 400;
    raw();
    raw();
    comes_on(4000);
}

static void charger_drops_to_5v_by_itself(void) {
    running();
    sim.contract = 1;
    sim_run(60);
    CHECK(tripped());
}

static void charger_stuck_at_20v(void) {
    running();
    sim.stuck_v = 20;
    sim_run(500);
    CHECK(tripped() && sim.vout_peak < 14);
    raw();
    sim_run(3000);
    CHECK(sim.enables == 1 && sim.leds == 0);
}

static void reset_leaves_raw_off(void) {
    running();
    sim_reset(RESET_WATCHDOG);
    sim_run(10000);
    CHECK(off() && sim.enables == 1);
}

static void random_abuse(void) {
    static const double foreign[] = { 0, 0, 0, 3.3, 5, 12, 20 };
    int powered = 0;
    for (unsigned seed = 0; seed < 200; seed++) {
        srand(seed);
        plugged_in();
        for (int i = 0; i < 60; i++) {
            switch (rand() % 9) {
            case 0: case 1: case 2: raw(); break;
            case 3: volts(); break;
            case 4: sim.load_ohm = rand() % 2 ? 0.1 : 0; break;
            case 5: sim.foreign_v = foreign[rand() % 7]; break;
            case 6: sim.stuck_v = rand() % 4 ? 0 : 20; break;
            case 7: sim.i2c_dead = rand() % 4 == 0; break;
            case 8: sim.cap_uf = rand() % 600; break;
            }
            sim_run(rand() % 2500);
            powered += on();
        }
        sim.load_ohm = sim.foreign_v = sim.stuck_v = 0;
        sim.cap_uf = 10;
        sim.i2c_dead = false;
        sim_power_on();
        sim_run(2500);
        raw();
        comes_on(4000);
    }
    CHECK(powered > 500);
}

int main(void) {
    TEST(raw_is_off_at_power_up);
    TEST(raw_button_toggles);
    TEST(volts_turns_raw_off_first);
    TEST(charger_without_12v);
    TEST(charger_with_only_12v);
    TEST(weak_chargers_never_give_raw);
    TEST(short_trips_and_stays_off);
    TEST(supply_on_raw_blocks_it);
    TEST(supply_connected_while_on);
    TEST(big_capacitor_can_be_switched_back_on);
    TEST(charger_drops_to_5v_by_itself);
    TEST(charger_stuck_at_20v);
    TEST(reset_leaves_raw_off);
    TEST(random_abuse);
    puts("midi: all passed");
}
