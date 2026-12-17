#pragma once
#include <stdint.h>
#include <stdbool.h>
extern int mock_boot_called, mock_boot_pin, mock_boot_active_low;
static inline void reset_usb_boot(uint32_t a, uint32_t b){ (void)a;(void)b; mock_boot_called = 1; mock_boot_pin = -1; }
static inline void rom_reset_usb_boot_extra(int pin, uint32_t mask, bool active_low){
    (void)mask; mock_boot_called = 1; mock_boot_pin = pin; mock_boot_active_low = active_low; }
