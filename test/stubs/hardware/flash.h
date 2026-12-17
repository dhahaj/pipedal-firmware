#pragma once
// Fake flash for test_settings.c: read through XIP_BASE, erased and programmed
// like the real part (erase sets 0xFF, programming can only clear bits).
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define FLASH_SECTOR_SIZE     4096u
#define FLASH_PAGE_SIZE       256u
#define PICO_FLASH_SIZE_BYTES (2 * FLASH_SECTOR_SIZE)
extern uint8_t mock_flash[PICO_FLASH_SIZE_BYTES];
extern int mock_flash_erases;
#define XIP_BASE ((uintptr_t)mock_flash)
static inline void flash_range_erase(uint32_t off, size_t n) {
    memset(mock_flash + off, 0xFF, n); mock_flash_erases++;
}
static inline void flash_range_program(uint32_t off, const uint8_t *d, size_t n) {
    for (size_t i = 0; i < n; i++) mock_flash[off + i] &= d[i];
}
