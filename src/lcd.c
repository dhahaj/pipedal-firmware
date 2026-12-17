// ST7735S driver for the Waveshare RP2350-LCD-0.96.
//
// Init sequence follows CircuitPython's board definition for this exact board
// (inversion ON, BGR). Landscape MADCTL 0x68 (MX|MV|BGR) with a (1, 26) RAM
// offset matches Waveshare's own demo for the 0.96" panel. The 80x160 glass
// sits centred in the controller's 132x162 RAM (26+80+26, 1+160+1), so the
// offset is the same whichever way DISPLAY_FLIP mirrors it.

#include "lcd.h"
#include "gfx.h"
#include "config.h"
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "hardware/gpio.h"
#include "hardware/pwm.h"
#include "hardware/clocks.h"

#define LCD_SPI     (WAVESHARE_LCD_SPI ? spi1 : spi0)
#define LCD_BAUD    (40 * 1000 * 1000)       // -> 37.5 MHz from a 150 MHz clk_peri
#define X_OFFSET    1
#define Y_OFFSET    26

#if DISPLAY_FLIP
#define MADCTL_VAL  0xA8                     // MY|MV|BGR   (landscape, rotated 180)
#else
#define MADCTL_VAL  0x68                     // MX|MV|BGR   (landscape)
#endif

#define BL_WRAP     999                      // PWM counts per period

static void cmd(uint8_t c, const uint8_t *data, size_t n) {
    gpio_put(WAVESHARE_LCD_CS_PIN, 0);
    gpio_put(WAVESHARE_LCD_DC_PIN, 0);
    spi_write_blocking(LCD_SPI, &c, 1);
    if (n) {
        gpio_put(WAVESHARE_LCD_DC_PIN, 1);
        spi_write_blocking(LCD_SPI, data, n);
    }
    gpio_put(WAVESHARE_LCD_CS_PIN, 1);
}

#define CMD(c, ...) do { static const uint8_t d_[] = { __VA_ARGS__ }; cmd((c), d_, sizeof(d_)); } while (0)
#define CMD0(c)     cmd((c), NULL, 0)

static void set_window(int x0, int y0, int x1, int y1) {
    x0 += X_OFFSET; x1 += X_OFFSET;
    y0 += Y_OFFSET; y1 += Y_OFFSET;
    uint8_t ca[4] = { (uint8_t)(x0 >> 8), (uint8_t)x0, (uint8_t)(x1 >> 8), (uint8_t)x1 };
    uint8_t ra[4] = { (uint8_t)(y0 >> 8), (uint8_t)y0, (uint8_t)(y1 >> 8), (uint8_t)y1 };
    cmd(0x2A, ca, 4);      // CASET
    cmd(0x2B, ra, 4);      // RASET
}

void lcd_push(void) {
    set_window(0, 0, GFX_W - 1, GFX_H - 1);
    gpio_put(WAVESHARE_LCD_CS_PIN, 0);
    gpio_put(WAVESHARE_LCD_DC_PIN, 0);
    uint8_t ramwr = 0x2C;
    spi_write_blocking(LCD_SPI, &ramwr, 1);
    gpio_put(WAVESHARE_LCD_DC_PIN, 1);
    // 16-bit frames send each RGB565 pixel MSB-first, which is what the
    // ST7735 wants, with no byte swapping of the framebuffer.
    spi_set_format(LCD_SPI, 16, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    spi_write16_blocking(LCD_SPI, &gfx_fb[0][0], GFX_W * GFX_H);
    spi_set_format(LCD_SPI, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    gpio_put(WAVESHARE_LCD_CS_PIN, 1);
}

void lcd_backlight(uint8_t percent) {
    if (percent > 100) percent = 100;
    // Square law: perceived brightness tracks the percentage far better than linear PWM.
    uint32_t level = ((uint32_t)percent * percent * (BL_WRAP + 1)) / 10000;
    pwm_set_gpio_level(WAVESHARE_LCD_BL_PIN, (uint16_t)level);
}

static void backlight_init(void) {
    gpio_set_function(WAVESHARE_LCD_BL_PIN, GPIO_FUNC_PWM);
    uint slice = pwm_gpio_to_slice_num(WAVESHARE_LCD_BL_PIN);
    pwm_config c = pwm_get_default_config();
    pwm_config_set_wrap(&c, BL_WRAP);
    // 30 kHz: above the audio band, so the backlight can't whine into a guitar rig.
    pwm_config_set_clkdiv(&c, (float)clock_get_hz(clk_sys) / (30000.0f * (BL_WRAP + 1)));
    pwm_init(slice, &c, true);
    pwm_set_gpio_level(WAVESHARE_LCD_BL_PIN, 0);
}

void lcd_init(void) {
    backlight_init();                                  // dark until the first clean frame

    spi_init(LCD_SPI, LCD_BAUD);
    spi_set_format(LCD_SPI, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    gpio_set_function(WAVESHARE_LCD_SCLK_PIN, GPIO_FUNC_SPI);
    gpio_set_function(WAVESHARE_LCD_TX_PIN, GPIO_FUNC_SPI);

    const uint pins[] = { WAVESHARE_LCD_CS_PIN, WAVESHARE_LCD_DC_PIN, WAVESHARE_LCD_RST_PIN };
    for (unsigned i = 0; i < 3; i++) {
        gpio_init(pins[i]);
        gpio_set_dir(pins[i], GPIO_OUT);
        gpio_put(pins[i], 1);
    }

    // Hardware reset
    gpio_put(WAVESHARE_LCD_RST_PIN, 0);
    sleep_ms(10);
    gpio_put(WAVESHARE_LCD_RST_PIN, 1);
    sleep_ms(120);

    CMD0(0x11);                                        // SLPOUT
    sleep_ms(120);
    CMD(0xB1, 0x01, 0x2C, 0x2D);                       // FRMCTR1
    CMD(0xB3, 0x01, 0x2C, 0x2D, 0x01, 0x2C, 0x2D);     // FRMCTR3
    CMD(0xB4, 0x07);                                   // INVCTR: line inversion
    CMD(0xC0, 0xA2, 0x02, 0x84);                       // PWCTR1
    CMD(0xC1, 0xC5);                                   // PWCTR2
    CMD(0xC2, 0x0A, 0x00);                             // PWCTR3
    CMD(0xC3, 0x8A, 0x2A);                             // PWCTR4
    CMD(0xC4, 0x8A, 0xEE);                             // PWCTR5
    CMD(0xC5, 0x0E);                                   // VMCTR1
    CMD(0x36, MADCTL_VAL);                             // MADCTL: landscape, BGR
    CMD(0x3A, 0x05);                                   // COLMOD: 16-bit RGB565
    CMD(0xE0, 0x02, 0x1C, 0x07, 0x12, 0x37, 0x32, 0x29, 0x2D,
              0x29, 0x25, 0x2B, 0x39, 0x00, 0x01, 0x03, 0x10);   // GMCTRP1
    CMD(0xE1, 0x03, 0x1D, 0x07, 0x06, 0x2E, 0x2C, 0x29, 0x2D,
              0x2E, 0x2E, 0x37, 0x3F, 0x00, 0x00, 0x02, 0x10);   // GMCTRN1
    CMD0(0x21);                                        // INVON: IPS glass needs it
    CMD0(0x13);                                        // NORON
    sleep_ms(10);

    gfx_clear(0);
    lcd_push();                                        // wipe power-on garbage first
    CMD0(0x29);                                        // DISPON
    sleep_ms(20);
    lcd_backlight(DISPLAY_BRIGHTNESS);
}
