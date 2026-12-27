#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
typedef unsigned int uint;
typedef uint64_t absolute_time_t;
#define __unused __attribute__((unused))
#define GPIO_IN 0
#define GPIO_OUT 1
extern uint32_t mock_ms; extern bool mock_pin_low[48];
extern bool mock_pin_out[48], mock_pin_level[48];   // pins the firmware drives, and to what
extern void (*mock_hook)(void);           // called on every sleep, to script inputs over time
static inline absolute_time_t get_absolute_time(void){ return mock_ms; }
static inline uint32_t to_ms_since_boot(absolute_time_t t){ return (uint32_t)t; }
static inline void sleep_ms(uint32_t ms){ mock_ms += ms; if (mock_hook) mock_hook(); }
static inline bool stdio_init_all(void){ return true; }
static inline void gpio_init(uint p){(void)p;}
static inline void gpio_set_dir(uint p, bool o){ mock_pin_out[p] = o; }
static inline void gpio_pull_up(uint p){(void)p;}
static inline bool gpio_get(uint p){ return !mock_pin_low[p]; }
static inline void gpio_put(uint p, bool v){ mock_pin_level[p] = v; }
