/* The Mini's saved voltage and lock, kept safe through a power cut at any
 * moment. Two pages of four 16-byte records, see docs/spec.md 2.5. */
#ifndef SETTINGS_H
#define SETTINGS_H

#include <stdbool.h>
#include <stdint.h>

typedef struct { uint8_t voltage; bool lock; } settings_t;

/* False when nothing valid is saved; `s` is then left alone. */
bool settings_load(settings_t *s);
/* False when it could not be saved. The old record then still stands. */
bool settings_save(const settings_t *s);

#endif
