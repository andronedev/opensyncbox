// Driver for the GSV2002 HDMI chip, for boards where the ESP32 configures it (no HK32 microcontroller).
//
// The HDMI input goes to the HDMI output unchanged and to the capture converter as RGB, scaled down to
// 1080p when the picture is too fast for it. The EDID of the TV is copied to the input, so the source sees
// the TV itself.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Provided by the platform. Registers have a 16-bit address: page in the high byte, offset in the low byte.
bool gsv_hal_read(uint16_t reg, uint8_t *data, size_t len);
bool gsv_hal_write(uint16_t reg, const uint8_t *data, size_t len);
void gsv_hal_reset(bool released);
void gsv_hal_sleep_ms(uint32_t ms);
uint32_t gsv_hal_now_ms(void);
void gsv_hal_log(const char *format, ...) __attribute__((format(printf, 1, 2)));

typedef enum { GSV_SDR, GSV_HDR10, GSV_HDR10_PLUS, GSV_DOLBY_VISION, GSV_HLG } gsv_hdr_t;

typedef struct {
    bool cable;             // a source is plugged in and powered
    bool sink;              // a TV is connected and its EDID was read
    bool active;            // the input is locked and its format is known
    bool interlaced;
    bool scaled;            // the capture output receives a picture scaled down to 1080p
    bool encrypted;         // the source encrypts the picture (HDCP)
    uint16_t width, height;
    uint8_t refresh_hz;
    float active_share;     // part of each line that holds picture, the rest is blanking
    uint16_t tmds_mhz;
    gsv_hdr_t hdr;
    uint32_t bus_errors;
} gsv_status_t;

// Resets and configures the chip. Returns false when it does not answer.
bool gsv_start(void);

// Follows plugging, format and encryption changes. Call it about every 10 ms.
void gsv_poll(void);

const gsv_status_t *gsv_status(void);
