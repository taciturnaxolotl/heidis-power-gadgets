#include "i2c.h"

#include "hal.h"

#define STRETCH_TRIES 200

/* Release the clock and wait for a slave that is holding it low. */
static bool clock_high(void) {
    hal_scl(true);
    for (int i = 0; i < STRETCH_TRIES; i++) {
        hal_i2c_delay();
        if (hal_scl_read()) return true;
    }
    return false;
}

static void clock_low(void) {
    hal_scl(false);
    hal_i2c_delay();
}

static void stop(void) {
    clock_low();
    hal_sda(false);
    hal_i2c_delay();
    clock_high();
    hal_sda(true);
    hal_i2c_delay();
}

static bool start(void) {
    hal_sda(true);
    if (!clock_high()) return false;
    /* A slave cut off mid-byte can hold SDA low. Clock it out. */
    for (int i = 0; i < 9 && !hal_sda_read(); i++) {
        clock_low();
        if (!clock_high()) return false;
    }
    if (!hal_sda_read()) return false;
    hal_sda(false);
    hal_i2c_delay();
    clock_low();
    return true;
}

static bool send(uint8_t byte) {
    for (uint8_t bit = 0x80; bit; bit >>= 1) {
        hal_sda(byte & bit);
        if (!clock_high()) return false;
        clock_low();
    }
    hal_sda(true);
    if (!clock_high()) return false;
    bool ack = !hal_sda_read();
    clock_low();
    return ack;
}

static bool receive(uint8_t *byte) {
    uint8_t value = 0;
    hal_sda(true);
    for (int i = 0; i < 8; i++) {
        if (!clock_high()) return false;
        value = (uint8_t)(value << 1) | hal_sda_read();
        clock_low();
    }
    /* One byte is all we ever read, so always NACK. */
    if (!clock_high()) return false;
    clock_low();
    *byte = value;
    return true;
}

bool i2c_read(uint8_t addr, uint8_t reg, uint8_t *value) {
    bool ok = start() && send((uint8_t)(addr << 1)) && send(reg)
           && start() && send((uint8_t)(addr << 1) | 1) && receive(value);
    stop();
    return ok;
}

bool i2c_write(uint8_t addr, uint8_t reg, uint8_t value) {
    bool ok = start() && send((uint8_t)(addr << 1)) && send(reg) && send(value);
    stop();
    return ok;
}
