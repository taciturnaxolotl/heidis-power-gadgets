#ifndef I2C_H
#define I2C_H

#include <stdbool.h>
#include <stdint.h>

/* Bit-banged so that a stuck bus can never hang the firmware. */
bool i2c_read(uint8_t addr, uint8_t reg, uint8_t *value);
bool i2c_write(uint8_t addr, uint8_t reg, uint8_t value);

#endif
