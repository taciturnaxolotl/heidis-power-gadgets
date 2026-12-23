#include "board.h"
#include "hw.h"

int main(void) {
    hw_init();
    board_init(hw_reset_cause());

    uint32_t last = hw_ms();
    while (1) {
        uint32_t now = hw_ms();
        if (now == last) continue;
        last = now;
        board_tick(now);
        /* Only here, so any hang resets the chip and drops the outputs. */
        hw_watchdog_kick();
    }
}
