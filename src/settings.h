// Calibration kept in the last 4 KB flash sector, so it survives UF2 updates
// (a UF2 only rewrites the sectors the firmware occupies).
#pragma once
#include <stdint.h>
#include <stdbool.h>

#define SETTINGS_EXP_SLOTS  4       // expression pedals the flash block has room for

// pedal: 0-based expression input. False if that pedal was never set up.
bool settings_load_exp(int pedal, uint16_t *heel, uint16_t *toe);

// Erases + programs flash with interrupts off. Only call while core 1 is
// stopped (nothing else may run from flash during the write).
// The other pedals' calibration is kept.
bool settings_save_exp(int pedal, uint16_t heel, uint16_t toe);
