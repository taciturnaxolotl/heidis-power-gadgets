#ifndef HW_H
#define HW_H

#include "board.h"

void hw_init(void);
reset_t hw_reset_cause(void);
uint32_t hw_ms(void);
void hw_watchdog_kick(void);

#endif
