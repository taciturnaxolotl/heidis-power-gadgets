#include "settings.h"

#include "hal.h"

#define RECORD 16
#define PER_PAGE (FLASH_PAGE / RECORD)
#define RECORDS (FLASH_PAGES * PER_PAGE)
#define OFF_SEQ 0
#define OFF_VALUE 2
#define OFF_CRC 12
#define OFF_COMMIT 14
#define VOLTAGES 4

static uint16_t crc16(const uint8_t *data, int len) {  /* CCITT-FALSE */
    uint16_t crc = 0xFFFF;
    while (len--) {
        crc ^= (uint16_t)(*data++ << 8);
        for (int i = 0; i < 8; i++)
            crc = crc & 0x8000 ? (uint16_t)(crc << 1) ^ 0x1021 : (uint16_t)(crc << 1);
    }
    return crc;
}

static uint16_t record_crc(uint16_t seq, uint16_t value) {
    uint8_t bytes[OFF_CRC];
    for (int i = 0; i < OFF_CRC; i++) bytes[i] = 0xFF;
    bytes[0] = (uint8_t)seq;
    bytes[1] = (uint8_t)(seq >> 8);
    bytes[2] = (uint8_t)value;
    bytes[3] = (uint8_t)(value >> 8);
    return crc16(bytes, OFF_CRC);
}

static uint16_t field(int record, int offset) {
    return hal_flash_read((uint8_t)(record * RECORD + offset));
}

static bool valid(int record) {
    uint16_t value = field(record, OFF_VALUE);
    for (int i = OFF_VALUE + 2; i < OFF_CRC; i += 2)
        if (field(record, i) != 0xFFFF) return false;
    return field(record, OFF_COMMIT) == 0
        && field(record, OFF_CRC) == record_crc(field(record, OFF_SEQ), value)
        && (value & 0xFF) < VOLTAGES && value >> 8 <= 1;
}

static bool blank(int record) {
    for (int i = 0; i < RECORD; i += 2)
        if (field(record, i) != 0xFFFF) return false;
    return true;
}

static int newest(void) {
    int best = -1;
    for (int i = 0; i < RECORDS; i++) {
        if (!valid(i)) continue;
        if (best < 0 || (int16_t)(field(i, OFF_SEQ) - field(best, OFF_SEQ)) > 0) best = i;
    }
    return best;
}

bool settings_load(settings_t *s) {
    int at = newest();
    if (at < 0) return false;
    uint16_t value = field(at, OFF_VALUE);
    s->voltage = (uint8_t)value;
    s->lock = value >> 8;
    return true;
}

/* First blank record in a page, or -1. */
static int space(int page) {
    for (int i = page * PER_PAGE; i < (page + 1) * PER_PAGE; i++)
        if (blank(i)) return i;
    return -1;
}

bool settings_save(const settings_t *s) {
    if (!hal_flash_ready()) return false;

    int last = newest();
    int page = last < 0 ? 0 : last / PER_PAGE;
    int to = space(page);
    if (to < 0) {
        /* Never erase the page holding the only good record. */
        if (last >= 0) page = !page;
        hal_flash_erase((uint8_t)page);
        to = page * PER_PAGE;
        if (!blank(to)) return false;
    }

    uint16_t seq = last < 0 ? 0 : (uint16_t)(field(last, OFF_SEQ) + 1);
    uint16_t value = (uint16_t)(s->voltage | s->lock << 8);
    uint8_t at = (uint8_t)(to * RECORD);
    hal_flash_write(at + OFF_SEQ, seq);
    hal_flash_write(at + OFF_VALUE, value);
    hal_flash_write(at + OFF_CRC, record_crc(seq, value));
    if (field(to, OFF_SEQ) != seq || field(to, OFF_VALUE) != value) return false;
    hal_flash_write(at + OFF_COMMIT, 0);  /* last: this makes it count */
    return valid(to);
}
