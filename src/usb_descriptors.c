// USB descriptors: class-compliant USB-MIDI 1.0 device, one cable in / one out.
// Linux (snd-usb-audio) names the ALSA client after USB_PRODUCT, so that string
// is what shows up in PiPedal's "Select MIDI Input..." list.

#include <string.h>
#include "tusb.h"
#include "pico/unique_id.h"

// pid.codes test VID/PID - fine for personal use. If you ever distribute
// these, request a free PID from pid.codes or Raspberry Pi.
#define USB_VID             0x1209
#define USB_PID             0x0001
#define USB_BCD_DEVICE      0x0100

#define USB_MANUFACTURER    "DIY"
#define USB_PRODUCT         "PiPedal Stomp"

//--------------------------------------------------------------------+
// Device descriptor
//--------------------------------------------------------------------+
static const tusb_desc_device_t desc_device = {
    .bLength            = sizeof(tusb_desc_device_t),
    .bDescriptorType    = TUSB_DESC_DEVICE,
    .bcdUSB             = 0x0200,
    .bDeviceClass       = 0x00,          // class defined per interface
    .bDeviceSubClass    = 0x00,
    .bDeviceProtocol    = 0x00,
    .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor           = USB_VID,
    .idProduct          = USB_PID,
    .bcdDevice          = USB_BCD_DEVICE,
    .iManufacturer      = 0x01,
    .iProduct           = 0x02,
    .iSerialNumber      = 0x03,
    .bNumConfigurations = 0x01,
};

const uint8_t *tud_descriptor_device_cb(void) {
    return (const uint8_t *)&desc_device;
}

//--------------------------------------------------------------------+
// Configuration descriptor
//--------------------------------------------------------------------+
enum {
    ITF_NUM_MIDI = 0,
    ITF_NUM_MIDI_STREAMING,
    ITF_NUM_TOTAL
};

#define EPNUM_MIDI_OUT      0x01
#define EPNUM_MIDI_IN       0x81

#define CONFIG_TOTAL_LEN    (TUD_CONFIG_DESC_LEN + TUD_MIDI_DESC_LEN)

static const uint8_t desc_configuration[] = {
    // config number, interface count, string index, total length, attributes, power (mA)
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0x00, 100),
    // interface number, string index, EP OUT, EP IN, EP size
    TUD_MIDI_DESCRIPTOR(ITF_NUM_MIDI, 0, EPNUM_MIDI_OUT, EPNUM_MIDI_IN, 64),
};

const uint8_t *tud_descriptor_configuration_cb(uint8_t index) {
    (void)index;
    return desc_configuration;
}

//--------------------------------------------------------------------+
// String descriptors
//--------------------------------------------------------------------+
enum {
    STRID_LANGID = 0,
    STRID_MANUFACTURER,
    STRID_PRODUCT,
    STRID_SERIAL,
};

static const char *const string_desc_arr[] = {
    [STRID_MANUFACTURER] = USB_MANUFACTURER,
    [STRID_PRODUCT]      = USB_PRODUCT,
};

static uint16_t desc_str[32 + 1];

const uint16_t *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
    (void)langid;
    size_t chr_count;
    char serial[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
    const char *str;

    switch (index) {
    case STRID_LANGID:
        desc_str[1] = 0x0409;            // English (US)
        chr_count = 1;
        break;

    default:
        if (index == STRID_SERIAL) {
            // Flash unique ID as the serial: two pedals can coexist on one Pi.
            pico_get_unique_board_id_string(serial, sizeof(serial));
            str = serial;
        } else if (index < TU_ARRAY_SIZE(string_desc_arr) && string_desc_arr[index]) {
            str = string_desc_arr[index];
        } else {
            return NULL;                 // includes 0xEE (MS OS descriptor) probes
        }

        chr_count = strlen(str);
        if (chr_count > 32) chr_count = 32;
        for (size_t i = 0; i < chr_count; i++) {
            desc_str[1 + i] = (uint16_t)str[i];   // ASCII -> UTF-16LE
        }
        break;
    }

    // first element: length (bytes) and descriptor type
    desc_str[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * chr_count + 2));
    return desc_str;
}
