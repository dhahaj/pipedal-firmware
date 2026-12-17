#pragma once
#include <stdint.h>
#include <stdbool.h>
#define BOARD_TUD_RHPORT 0
#define TUSB_ROLE_DEVICE 1
#define TUSB_SPEED_AUTO 0
typedef struct { int role; int speed; } tusb_rhport_init_t;
extern bool mock_mounted;
void mock_record(const uint8_t *m, uint32_t n);
static inline bool tusb_init(int p, const tusb_rhport_init_t *i){(void)p;(void)i;return true;}
static inline void tud_task(void){}
static inline bool tud_midi_mounted(void){ return mock_mounted; }
static inline uint32_t tud_midi_stream_write(uint8_t c, const uint8_t *b, uint32_t n){(void)c; mock_record(b,n); return n;}
static inline uint32_t tud_midi_available(void){ return 0; }
static inline bool tud_midi_packet_read(uint8_t p[4]){(void)p; return false;}
