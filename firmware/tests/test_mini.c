#include <string.h>

#include "mini.h"
#include "settings.h"
#include "sim.h"

static bool on(void) { return mini_state() == ST_ON; }
static bool latched(void) { return mini_state() == ST_LATCHED; }
static bool unavailable(void) { return mini_state() == ST_UNAVAILABLE; }
static bool is_foreign(void) { return mini_state() == ST_FOREIGN; }
static bool is_backing_off(void) { return mini_state() == ST_BACKOFF; }

static void comes_on(uint32_t ms) {
    CHECK(sim_until(on, ms));
    sim_run(20);
    CHECK(on());
}

static void tap(void) { sim_tap(&sim.btn_a); }
static void long_press(void) { sim_press(&sim.btn_a, 2200); }

/* A board that already has a voltage saved, plugged in and past its hold-off. */
static void board_with(rail_t rail) {
    settings_t s = { .voltage = (uint8_t)rail };
    sim_new(false);
    CHECK(settings_save(&s));
}

static void running(rail_t rail) {
    board_with(rail);
    sim_power_on();
    comes_on(5000);
}

/* ---- choosing ---- */

static void new_module_stays_off(void) {
    sim_new(false);
    sim_power_on();
    uint8_t seen = 0;
    for (int i = 0; i < 5000; i++) {
        sim_run(1);
        seen |= sim.leds;
    }
    CHECK(sim.enables == 0 && sim.vout < 0.1);
    CHECK(mini_state() == ST_PICK && seen == 0x0F);
}

static void first_tap_picks_5v(void) {
    sim_new(false);
    sim_power_on();
    sim_run(1500);
    tap();
    comes_on(3000);
    NEAR(sim.vout, 5, 0.3);
    CHECK(sim.leds == LED_RAIL(RAIL_5V));
}

static void every_rail_works(void) {
    static const double want[RAILS] = { 3.35, 5, 9, 12 };
    running(RAIL_12V);
    for (int i = 0; i < RAILS; i++) {
        NEAR(sim.vout, want[(i + 3) % 4], 0.3);
        CHECK(sim.leds == LED_RAIL((i + 3) % 4));
        tap();
        CHECK(!sim.out[OUT_RAW] && !sim.out[OUT_3V3SW]);
        tap();
        comes_on(4000);
    }
}

static void stepping_never_powers_the_rails_between(void) {
    running(RAIL_3V3);
    int before = sim.enables;
    for (int i = 0; i < 4; i++) {  /* off, then 5V, 9V, 12V */
        tap();
        sim_run(500);
        CHECK(sim.enables == before);
    }
    comes_on(4000);
    CHECK(sim.enables == before + 1);
    NEAR(sim.vout, 12, 0.3);
}

static void a_bump_keeps_the_voltage(void) {
    running(RAIL_5V);
    tap();
    CHECK(!on());
    comes_on(3000);
    NEAR(sim.vout, 5, 0.3);
}

static void choice_survives_unplugging(void) {
    running(RAIL_5V);
    tap(); tap();
    comes_on(4000);
    sim_power_on();
    sim_run(990);
    CHECK(sim.enables == 2);  /* held off for the first second */
    comes_on(3000);
    NEAR(sim.vout, 9, 0.3);
}

static void lock_works(void) {
    running(RAIL_9V);
    long_press();
    CHECK(on());
    tap();
    CHECK(on());
    sim_power_on();
    comes_on(3000);
    tap();
    CHECK(on());
    long_press();
    tap();
    CHECK(!on());
}

static void held_button_at_power_up_does_nothing(void) {
    board_with(RAIL_5V);
    sim.btn_a = true;
    sim_power_on();
    sim_run(4000);
    CHECK(on());
    sim.btn_a = false;
    sim_run(100);
    CHECK(on());
}

/* 12V must be gone from VBUS before a 5V output turns on. */
static void step_down_never_overshoots(void) {
    static const double caps[] = { 1, 10, 100, 400 };
    for (int i = 0; i < 4; i++) {
        running(RAIL_12V);
        sim.cap_uf = caps[i];
        tap(); tap(); tap();  /* off, 3V3, 5V */
        sim_run(100);
        sim.vout_peak = 0;
        sim_until(on, 200);
        while (sim.vout > 1) sim_run(1);
        sim.vout_peak = 0;
        comes_on(4000);
        NEAR(sim.vout, 5, 0.3);
        CHECK(sim.vout_peak < 5.7);
    }
}

/* ---- chargers ---- */

static void legacy_3a_charger(void) {
    board_with(RAIL_5V);
    memset(sim.offer_ma, 0, sizeof sim.offer_ma);
    sim.legacy_code = 3;
    sim_power_on();
    comes_on(4000);
    tap(); tap();  /* 9V and 12V are skipped */
    comes_on(4000);
    NEAR(sim.vout, 3.35, 0.3);
}

static void legacy_port_gives_5v_only(void) {
    board_with(RAIL_5V);
    memset(sim.offer_ma, 0, sizeof sim.offer_ma);
    sim_power_on();
    comes_on(4000);
    tap(); tap(); tap();
    comes_on(4000);
    NEAR(sim.vout, 5, 0.3);
}

static void charger_20w_gives_all_four(void) {
    running(RAIL_3V3);
    sim.offer_ma[1] = 2220;
    sim.offer_ma[2] = 1670;
    sim_power_on();
    for (int rail = 0; rail < RAILS; rail++) {
        comes_on(4000);
        CHECK(sim.leds == LED_RAIL(rail));
        tap(); tap();
    }
}

static void weak_rails_are_skipped(void) {
    board_with(RAIL_5V);
    sim.offer_ma[1] = 700;
    sim_power_on();
    comes_on(4000);
    tap(); tap();
    comes_on(4000);
    NEAR(sim.vout, 12, 0.3);
}

static void regulator_takes_9v_when_5v_is_weak(void) {
    board_with(RAIL_3V3);
    sim.offer_ma[0] = 1500;
    sim_power_on();
    comes_on(4000);
    CHECK(sim.contract == 2);
    NEAR(sim.vout, 3.35, 0.2);
}

static void missing_rail_is_never_replaced(void) {
    board_with(RAIL_12V);
    sim.offer_ma[2] = 0;
    sim_power_on();
    CHECK(sim_until(unavailable, 4000));
    uint8_t all = 0xFF, any = 0;
    for (int i = 0; i < 10000; i++) {
        sim_run(1);
        all &= sim.leds;
        any |= sim.leds;
    }
    CHECK(sim.enables == 0);
    CHECK(all == LED_RED && any == (LED_RED | LED_RAIL(RAIL_12V)));
    sim.offer_ma[2] = 3000;  /* still saved, so it comes up on a better charger */
    sim_power_on();
    comes_on(4000);
    NEAR(sim.vout, 12, 0.3);
}

static void charger_that_ignores_us(void) {
    board_with(RAIL_9V);
    sim.deaf = true;
    sim_power_on();
    CHECK(sim_until(latched, 20000));
    CHECK(sim.enables == 0);
}

static void cable_drop_is_not_a_fault(void) {
    running(RAIL_5V);
    sim.load_a = 2;
    sim.droop = 0.6;
    sim_run(5000);
    CHECK(on() && sim.enables == 1);
}

static void big_capacitor_and_full_load(void) {
    for (int rail = 0; rail < RAILS; rail++) {
        board_with((rail_t)rail);
        sim.cap_uf = 400;
        sim.load_a = 2;
        sim_power_on();
        comes_on(4000);
        sim_run(1000);
        CHECK(on() && sim.enables == 1);
    }
}

/* ---- faults ---- */

static void dead_short_latches_after_three_retries(void) {
    for (int rail = 0; rail < RAILS; rail++) {
        board_with((rail_t)rail);
        sim.load_ohm = 0.05;
        sim_power_on();
        CHECK(sim_until(latched, 20000));
        CHECK(sim.enables == 4 && sim.leds == LED_RED);
        sim_run(30000);
        CHECK(sim.enables == 4);
        tap();
        CHECK(latched());  /* only a long press clears it */
        sim.load_ohm = 0;
        long_press();
        comes_on(4000);
    }
}

static void latch_clears_on_unplugging(void) {
    board_with(RAIL_5V);
    sim.load_ohm = 0.05;
    sim_power_on();
    CHECK(sim_until(latched, 20000));
    sim_reset(RESET_OTHER);
    sim_run(2000);
    CHECK(latched());
    sim.load_ohm = 0;
    sim_power_on();
    comes_on(4000);
}

static void brief_short_recovers(void) {
    running(RAIL_12V);
    sim.load_ohm = 0.1;
    sim_run(50);
    CHECK(!on());
    sim.load_ohm = 0;
    comes_on(3000);
}

static void retries_come_back_after_a_minute(void) {
    running(RAIL_5V);
    for (int i = 0; i < 6; i++) {
        sim.load_ohm = 0.1;
        sim_run(50);
        sim.load_ohm = 0;
        comes_on(3000);
        sim_run(61000);
    }
    for (int i = 0; i < 4; i++) {
        comes_on(8000);
        sim.load_ohm = 0.1;
        sim_run(50);
        sim.load_ohm = 0;
    }
    CHECK(latched());
}

static void short_on_3v3_is_caught(void) {
    running(RAIL_3V3);
    sim.load_ohm = 0.1;
    sim_run(50);
    CHECK(!sim.out[OUT_3V3SW]);
}

static void supply_already_on_the_output(void) {
    static const double supply[] = { 1.5, 3.3, 5, 12, 20 };
    for (int i = 0; i < 5; i++) {
        board_with(RAIL_5V);
        sim.foreign_v = sim.vout = supply[i];
        sim_power_on();
        CHECK(sim_until(is_foreign, 3000));
        sim_run(5000);
        CHECK(is_foreign() && sim.enables == 0 && !(sim.leds & 0x0F));
        sim.foreign_v = 0;
        comes_on(8000);
    }
}

static void supply_connected_while_running(void) {
    static const double supply[] = { 9, 12, 20 };
    for (int rail = RAIL_3V3; rail <= RAIL_5V; rail++) {
        for (int i = 0; i < 3; i++) {
            running((rail_t)rail);
            sim.foreign_v = supply[i];
            sim_run(300);
            CHECK(is_foreign());
            tap();  /* must not try to drain it either */
            sim_run(3000);
            CHECK(is_foreign() && sim.enables == 1);
        }
    }
}

static void oversized_capacitor_is_reported(void) {
    running(RAIL_12V);
    sim.cap_uf = 5000;
    tap();
    CHECK(sim_until(latched, 3000));
    CHECK(mini_fault() == FAULT_DISCHARGE);
}

static void charger_drops_to_5v_by_itself(void) {
    running(RAIL_12V);
    sim.offer_ma[1] = sim.offer_ma[2] = 0;
    sim.contract = 1;
    sim_run(60);
    CHECK(!sim.out[OUT_RAW]);
    CHECK(mini_fault() == FAULT_CONTRACT);
    CHECK((sim.leds & LED_RED) && (sim.leds & LED_RAIL(RAIL_12V)));
    CHECK(sim_until(unavailable, 3000));
}

static void charger_sags(void) {
    running(RAIL_9V);
    sim.droop = 2.5;
    sim_run(400);
    CHECK(!sim.out[OUT_RAW] && mini_fault() == FAULT_SAG);
    sim.droop = 0;
    comes_on(4000);
}

static void charger_stuck_at_20v(void) {
    running(RAIL_12V);
    sim.stuck_v = 20;
    sim_run(500);
    CHECK(mini_state() == ST_OVLO && !sim.out[OUT_RAW]);
    int before = sim.enables;
    sim_run(20000);
    CHECK(sim.enables == before && sim.vout_peak < 14);
    sim.stuck_v = 0;
    comes_on(5000);
}

static void too_much_voltage_cuts_off_fast(void) {
    running(RAIL_5V);
    sim.stuck_v = 9;
    CHECK(sim_until(is_backing_off, 20));
    CHECK(mini_fault() == FAULT_OVERVOLTAGE && sim.vout_peak < 6.5);
}

static void pd_chip_goes_quiet(void) {
    running(RAIL_9V);
    sim.i2c_dead = true;
    sim_run(200);
    CHECK(!sim.out[OUT_RAW] && mini_fault() == FAULT_PD_CHIP);
    sim.i2c_dead = false;
    comes_on(5000);
}

static void repeated_hangs_latch(void) {
    running(RAIL_5V);
    for (int i = 0; i < 3; i++) {
        sim_reset(RESET_WATCHDOG);
        comes_on(4000);
    }
    sim_reset(RESET_WATCHDOG);
    sim_run(3000);
    CHECK(latched());
}

/* ---- saved settings ---- */

static void saving_survives_a_power_cut_anywhere(void) {
    for (int cut = 1; cut <= 6; cut++) {
        for (int seed = 0; seed < 300; seed++) {
            srand((unsigned)seed);
            sim_new(false);
            settings_t want = { .voltage = 1 }, got;
            CHECK(settings_save(&want));
            for (int n = 0; n < 40; n++) {
                settings_t next = { (uint8_t)(rand() % 4), rand() % 2 };
                bool dies = rand() % 3 == 0;
                sim.flash_budget = dies ? cut : 0;
                bool saved = settings_save(&next);
                bool died = sim.flash_cut;
                sim.flash_cut = false;
                sim.flash_budget = 0;
                CHECK(settings_load(&got));  /* always something valid */
                bool is_new = got.voltage == next.voltage && got.lock == next.lock;
                bool is_old = got.voltage == want.voltage && got.lock == want.lock;
                CHECK(died ? is_new || is_old : saved && is_new);
                want = got;
            }
        }
    }
}

static void sequence_number_wraps(void) {
    sim_new(false);
    settings_t s = {0}, got;
    for (int i = 0; i < 70000; i++) {
        s.voltage = i % 4;
        CHECK(settings_save(&s) && settings_load(&got) && got.voltage == s.voltage);
    }
}

static void no_flash_writes_on_a_low_supply(void) {
    running(RAIL_5V);
    sim.low_vdd = true;
    tap(); tap();
    comes_on(4000);  /* still works, just isn't remembered */
    NEAR(sim.vout, 9, 0.3);
}

/* ---- everything at once ---- */

static void random_abuse(void) {
    static const double foreign[] = { 0, 0, 0, 3.3, 5, 12, 20 };
    static const uint16_t offers[] = { 0, 700, 1500, 2220, 3000 };
    int powered = 0;
    for (unsigned seed = 0; seed < 150; seed++) {
        srand(seed);
        board_with((rail_t)(rand() % 4));
        sim_power_on();
        for (int i = 0; i < 60; i++) {
            switch (rand() % 11) {
            case 0: case 1: case 2: tap(); break;
            case 3: long_press(); break;
            case 4: sim.load_ohm = rand() % 2 ? 0.1 : 0; break;
            case 5:
                sim.foreign_v = foreign[rand() % 7];
                break;
            case 6: sim.stuck_v = rand() % 4 ? 0 : 20; break;
            case 7: sim.cap_uf = rand() % 600; break;
            case 8: sim.i2c_dead = rand() % 4 == 0; break;
            case 9:
                for (int k = 0; k < 3; k++) sim.offer_ma[k] = offers[rand() % 5];
                if (rand() % 2) sim_power_on();
                break;
            case 10: sim_reset(rand() % 2 ? RESET_WATCHDOG : RESET_OTHER); break;
            }
            sim_run(rand() % 2500);
            powered += on();
        }
        /* Put everything right, and it must always come back. */
        sim.load_ohm = sim.foreign_v = sim.stuck_v = 0;
        sim.cap_uf = 10;
        sim.i2c_dead = false;
        for (int k = 0; k < 3; k++) sim.offer_ma[k] = 3000;
        sim_power_on();
        comes_on(8000);
    }
    CHECK(powered > 500);
}

int main(void) {
    TEST(new_module_stays_off);
    TEST(first_tap_picks_5v);
    TEST(every_rail_works);
    TEST(stepping_never_powers_the_rails_between);
    TEST(a_bump_keeps_the_voltage);
    TEST(choice_survives_unplugging);
    TEST(lock_works);
    TEST(held_button_at_power_up_does_nothing);
    TEST(step_down_never_overshoots);
    TEST(legacy_3a_charger);
    TEST(legacy_port_gives_5v_only);
    TEST(charger_20w_gives_all_four);
    TEST(weak_rails_are_skipped);
    TEST(regulator_takes_9v_when_5v_is_weak);
    TEST(missing_rail_is_never_replaced);
    TEST(charger_that_ignores_us);
    TEST(cable_drop_is_not_a_fault);
    TEST(big_capacitor_and_full_load);
    TEST(dead_short_latches_after_three_retries);
    TEST(latch_clears_on_unplugging);
    TEST(brief_short_recovers);
    TEST(retries_come_back_after_a_minute);
    TEST(short_on_3v3_is_caught);
    TEST(supply_already_on_the_output);
    TEST(supply_connected_while_running);
    TEST(oversized_capacitor_is_reported);
    TEST(charger_drops_to_5v_by_itself);
    TEST(charger_sags);
    TEST(charger_stuck_at_20v);
    TEST(too_much_voltage_cuts_off_fast);
    TEST(pd_chip_goes_quiet);
    TEST(repeated_hangs_latch);
    TEST(saving_survives_a_power_cut_anywhere);
    TEST(sequence_number_wraps);
    TEST(no_flash_writes_on_a_low_supply);
    TEST(random_abuse);
    puts("mini: all passed");
}
