#pragma once
#include <stdint.h>
#define ADC_BASE_PIN 26
extern uint16_t mock_adc[4];             // reading per ADC channel: [0] = GP26, [1] = GP27 ...
extern unsigned mock_adc_sel;            // channel picked by the last adc_select_input()
static inline void adc_init(void){}
static inline void adc_gpio_init(unsigned p){(void)p;}
static inline void adc_select_input(unsigned c){ mock_adc_sel = c & 3; }
static inline uint16_t adc_read(void){ return mock_adc[mock_adc_sel]; }
