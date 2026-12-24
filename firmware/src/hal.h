/* What the board logic needs from the hardware. hw.c implements this on the
 * CH32V003, tests/sim.c implements it on a computer. */
#ifndef HAL_H
#define HAL_H

#include <stdbool.h>
#include <stdint.h>

/* Voltages, in millivolts at the rail itself (dividers already undone). */
enum { ADC_VBUS, ADC_OUT, ADC_BUCK };

/* Outputs. All start low, and every enable also has a pull-down. */
enum { OUT_RAW, OUT_BUCK, OUT_3V3SW, OUT_DISCHARGE, OUT_LED_ERR };

/* Inputs. IN_PG_RAW is true while the RAW switch is on and its output is above
 * about 3.6V. An overload alone does not make it false. */
enum { IN_BTN_A, IN_BTN_B, IN_PG_RAW };

uint16_t hal_mv(uint8_t channel);
void hal_out(uint8_t pin, bool on);
bool hal_in(uint8_t pin);
void hal_leds(uint8_t mask);

/* I2C lines, open drain: true releases the line. */
void hal_sda(bool high);
void hal_scl(bool high);
bool hal_sda_read(void);
bool hal_scl_read(void);
void hal_i2c_delay(void);

/* Two 64-byte flash pages kept out of the program image. */
#define FLASH_PAGE 64
#define FLASH_PAGES 2
uint16_t hal_flash_read(uint8_t offset);
void hal_flash_write(uint8_t offset, uint16_t value);
void hal_flash_erase(uint8_t page);
/* False when the supply is too low to program flash safely. */
bool hal_flash_ready(void);

#endif
