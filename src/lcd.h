// ST7735S 160x80 IPS panel on the Waveshare RP2350-LCD-0.96 (SPI1).
#pragma once
#include <stdint.h>

// Pins come from the SDK board header (PICO_BOARD=waveshare_rp2350_lcd_0.96);
// fall back to the same wiring if built for another board.
#ifndef WAVESHARE_LCD_SPI
#define WAVESHARE_LCD_SPI      1
#define WAVESHARE_LCD_DC_PIN   8
#define WAVESHARE_LCD_CS_PIN   9
#define WAVESHARE_LCD_SCLK_PIN 10
#define WAVESHARE_LCD_TX_PIN   11
#define WAVESHARE_LCD_RST_PIN  12
#define WAVESHARE_LCD_BL_PIN   25
#endif


void lcd_init(void);                  // reset, configure, clear to black, backlight on (~270 ms)
void lcd_push(void);                  // send the whole gfx framebuffer (~5.5 ms at 37.5 MHz)
void lcd_backlight(uint8_t percent);  // 0-100, perceptual curve, 30 kHz PWM
