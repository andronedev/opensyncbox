// Interface of the Rust core (firmware/rust/ffi).
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OSB_FRAME_OPEN 4416
#define OSB_FRAME_STOCK 768
#define OSB_STRIP_BYTES 1536
#define OSB_SETTINGS 24
#define OSB_DDP_MAX 206

// The settings the firmware itself looks at. Same numbers as firmware/rust/core/src/settings.rs.
#define OSB_BRIGHTNESS 11
#define OSB_ENABLED 19
#define OSB_SOURCE 22  // 0 the picture, 1 a plain colour
#define OSB_COLOUR 23  // 0xRRGGBB

typedef struct osb_engine osb_engine;

typedef struct {
  uint8_t signal;
  uint8_t transfer;  // 0 SDR, 1 HDR10, 2 HLG
  uint8_t refresh;
  uint8_t esp32_version;  // times ten
  uint16_t width;
  uint16_t height;
  uint16_t dropouts;
  uint8_t live;
  uint8_t still;
} osb_info_t;

typedef struct {
  // 0xRRGGBB, or negative without a change.
  int32_t left;
  int32_t right;
  // In thousandths, or negative without a change.
  int32_t brightness;
} osb_ambient_t;

osb_engine *osb_start(void);
uint16_t osb_crc16(const uint8_t *data, size_t len);
void osb_prepare(uint8_t *buffer, size_t len);
int32_t osb_push(osb_engine *engine, const uint8_t *buffer, size_t len, uint32_t now_us);
void osb_tick(osb_engine *engine, uint32_t now_us);
size_t osb_encode(const osb_engine *engine, uint8_t *out, size_t len);
const uint8_t *osb_colours(const osb_engine *engine, uint32_t *zones);
int32_t osb_get(const osb_engine *engine, uint8_t setting);
void osb_set(osb_engine *engine, uint8_t setting, int32_t value);
void osb_fade(osb_engine *engine, uint32_t milliseconds);
int32_t osb_ddp(osb_engine *engine, const uint8_t *data, size_t len, uint32_t now_us);
int32_t osb_ambient(osb_engine *engine, osb_ambient_t *ambient, uint32_t now_us);
void osb_test(osb_engine *engine, uint32_t first, uint32_t count, uint32_t colour, uint32_t now_us);
void osb_range(uint8_t setting, int32_t *min, int32_t *max);
void osb_info(const osb_engine *engine, osb_info_t *info);

#ifdef __cplusplus
}
#endif
