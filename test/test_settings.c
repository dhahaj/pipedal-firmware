// Host-side tests for src/settings.c (per-pedal calibration in the last flash
// sector). Build + run: make -C test
//
// Compiles the real settings.c against a fake flash (test/stubs/hardware/flash.h)
// that erases to 0xFF and programs by clearing bits, like the real part.

#include <stdio.h>
#include <string.h>
#include "settings.c"

uint8_t mock_flash[PICO_FLASH_SIZE_BYTES];
int mock_flash_erases;

static int fails;
static void check(const char *name, bool ok) {
    printf("%-46s %s\n", name, ok ? "PASS" : "FAIL");
    fails += !ok;
}

static void erase_all(void) { memset(mock_flash, 0xFF, sizeof mock_flash); }

// The block the single-pedal firmware (settings v1) leaves in flash. This is
// what every pedal already in use holds when it gets this update.
static void write_v1_block(uint16_t heel, uint16_t toe) {
    struct { uint32_t magic; uint16_t version, heel, toe, reserved; uint32_t crc; } b =
        { 0x50535450u, 1, heel, toe, 0, 0 };
    b.crc = crc32(&b, offsetof(__typeof__(b), crc));
    erase_all();
    memcpy(mock_flash + SETTINGS_OFFSET, &b, sizeof b);
}

static bool has(int pedal, uint16_t heel, uint16_t toe) {
    uint16_t h = 0, t = 0;
    return settings_load_exp(pedal, &h, &t) && h == heel && t == toe;
}
static bool unset(int pedal) {
    uint16_t h, t;
    return !settings_load_exp(pedal, &h, &t);
}

int main(void) {
    erase_all();
    check("Erased flash: no pedal set up", unset(0) && unset(1));

    write_v1_block(312, 3890);
    check("Old v1 block still loads as EXP 1", has(0, 312, 3890));
    check("Old v1 block: EXP 2 not set up", unset(1));

    check("Saving EXP 2 on top of a v1 block", settings_save_exp(1, 400, 3700));
    check("...EXP 2 reads back", has(1, 400, 3700));
    check("...EXP 1 from the v1 block is kept", has(0, 312, 3890));

    check("Re-saving EXP 1", settings_save_exp(0, 100, 4000));
    check("...EXP 1 reads back the new values", has(0, 100, 4000));
    check("...EXP 2 is kept", has(1, 400, 3700));

    erase_all();
    check("Saving EXP 2 alone on erased flash", settings_save_exp(1, 50, 4050));
    check("...EXP 2 reads back, EXP 1 still not set up", has(1, 50, 4050) && unset(0));

    mock_flash[SETTINGS_OFFSET + 8] ^= 0x01;                // one flipped bit in the block
    check("Corrupted block (bad CRC): nothing loads", unset(0) && unset(1));

    erase_all();
    int erases = mock_flash_erases;
    check("Pedal index out of range is refused",
          !settings_save_exp(SETTINGS_EXP_SLOTS, 1, 2) && !settings_save_exp(-1, 1, 2) &&
          unset(SETTINGS_EXP_SLOTS) && unset(-1));
    check("...without touching flash", mock_flash_erases == erases);

    printf("\n%s (%d failure%s)\n", fails ? "FAILED" : "ALL PASS", fails, fails == 1 ? "" : "s");
    return fails != 0;
}
