#include <stddef.h>
#include <string.h>
#include "settings.h"
#include "pico/stdlib.h"
#include "hardware/flash.h"
#include "hardware/sync.h"

#ifndef PICO_FLASH_SIZE_BYTES
#define PICO_FLASH_SIZE_BYTES (4 * 1024 * 1024)
#endif

#define SETTINGS_OFFSET   (PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE)
#define SETTINGS_MAGIC    0x50535450u        // "PTSP"
#define SETTINGS_VERSION  2                  // v2: one heel/toe pair per pedal
#define EXP_UNSET         0xFFFFu            // heel/toe of a pedal that was never set up

typedef struct { uint16_t heel, toe; } exp_cal_t;

typedef struct {
    uint32_t  magic;
    uint16_t  version;
    uint16_t  reserved;
    exp_cal_t exp[SETTINGS_EXP_SLOTS];
    uint32_t  crc;
} settings_blob_t;

// What the single-pedal firmware wrote. Still read (as pedal 0) so an update
// keeps the expression setup the pedal already has.
typedef struct {
    uint32_t magic;
    uint16_t version;                        // 1
    uint16_t heel;
    uint16_t toe;
    uint16_t reserved;
    uint32_t crc;
} settings_v1_t;

_Static_assert(sizeof(settings_blob_t) <= FLASH_PAGE_SIZE, "settings must fit one flash page");

static uint32_t crc32(const void *data, size_t len) {
    const uint8_t *p = data;
    uint32_t crc = 0xFFFFFFFFu;
    while (len--) {
        crc ^= *p++;
        for (int i = 0; i < 8; i++) crc = (crc >> 1) ^ (0xEDB88320u & -(crc & 1));
    }
    return ~crc;
}

// Every pedal's stored calibration, EXP_UNSET where there is none.
static void load_all(exp_cal_t cal[SETTINGS_EXP_SLOTS]) {
    const void *flash = (const void *)(XIP_BASE + SETTINGS_OFFSET);
    for (int i = 0; i < SETTINGS_EXP_SLOTS; i++) cal[i] = (exp_cal_t){ EXP_UNSET, EXP_UNSET };

    settings_blob_t b;
    memcpy(&b, flash, sizeof(b));
    if (b.magic != SETTINGS_MAGIC) return;
    if (b.version == SETTINGS_VERSION) {
        if (b.crc == crc32(&b, offsetof(settings_blob_t, crc))) memcpy(cal, b.exp, sizeof(b.exp));
    } else if (b.version == 1) {
        settings_v1_t v1;
        memcpy(&v1, flash, sizeof(v1));
        if (v1.crc == crc32(&v1, offsetof(settings_v1_t, crc))) cal[0] = (exp_cal_t){ v1.heel, v1.toe };
    }
}

bool settings_load_exp(int pedal, uint16_t *heel, uint16_t *toe) {
    if (pedal < 0 || pedal >= SETTINGS_EXP_SLOTS) return false;
    exp_cal_t cal[SETTINGS_EXP_SLOTS];
    load_all(cal);
    if (cal[pedal].heel > 4095 || cal[pedal].toe > 4095) return false;   // unset (or junk)
    *heel = cal[pedal].heel;
    *toe = cal[pedal].toe;
    return true;
}

bool settings_save_exp(int pedal, uint16_t heel, uint16_t toe) {
    if (pedal < 0 || pedal >= SETTINGS_EXP_SLOTS) return false;
    static uint8_t page[FLASH_PAGE_SIZE];
    settings_blob_t b = { .magic = SETTINGS_MAGIC, .version = SETTINGS_VERSION };
    load_all(b.exp);                                   // keep the other pedals' setup
    b.exp[pedal] = (exp_cal_t){ heel, toe };
    b.crc = crc32(&b, offsetof(settings_blob_t, crc));
    memset(page, 0xFF, sizeof(page));
    memcpy(page, &b, sizeof(b));

    uint32_t irq = save_and_disable_interrupts();
    flash_range_erase(SETTINGS_OFFSET, FLASH_SECTOR_SIZE);
    flash_range_program(SETTINGS_OFFSET, page, FLASH_PAGE_SIZE);
    restore_interrupts(irq);

    uint16_t h, t;                                     // read back through XIP to confirm
    return settings_load_exp(pedal, &h, &t) && h == heel && t == toe;
}
