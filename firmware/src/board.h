/* Each board provides these two; main.c calls them. */
#ifndef BOARD_H
#define BOARD_H

#include <stdbool.h>
#include <stdint.h>

typedef enum { RESET_POWER, RESET_WATCHDOG, RESET_OTHER } reset_t;

void board_init(reset_t reset);
void board_tick(uint32_t now_ms);

/* Survives every reset except a loss of power. */
#ifdef __riscv
#define NOINIT __attribute__((section(".noinit")))
#else
#define NOINIT
#endif

#endif
