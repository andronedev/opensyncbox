// The chip multiplies (Cr or R, Y or G, Cb or B) by a 3x3 matrix and adds an offset, for R, G and B in turn.
// Each row has four 13-bit signed numbers, 2048 = 1.0; the offset is a fraction of the full code range.
#include "gsv2002_color.h"

#define ONE 2048
#define ENABLE 0x80
#define UNITS_OF_2048 0x20

static void put_row(uint8_t *out, float cr, float y, float cb, float offset)
{
    const float row[4] = {cr, y, cb, offset};
    for (int i = 0; i < 4; i++) {
        const float scaled = row[i] * ONE;
        const uint16_t code = (uint16_t) (int) (scaled < 0 ? scaled - 0.5f : scaled + 0.5f) & 0x1fff;
        out[2 * i] = (uint8_t) (code >> 8);
        out[2 * i + 1] = (uint8_t) code;
    }
}

bool gsv_color_coefficients(const gsv_color_t *in, uint8_t out[24])
{
    // Limited range: luma and RGB use 219 codes from 16, chroma uses 224 codes around 128.
    const float luma_gain = in->full_range ? 219.0f / 255 : 1;
    const float chroma_gain = in->full_range ? 219.0f / 255 : 219.0f / 224;
    const float black = in->full_range ? 16.0f / 256 : 0;

    if (!in->ycc) {
        if (!in->full_range) return false;
        put_row(out, luma_gain, 0, 0, black);
        put_row(out + 8, 0, luma_gain, 0, black);
        put_row(out + 16, 0, 0, luma_gain, black);
    } else {
        static const struct { float kr, kb; } weights[] = {
            [GSV_BT601] = {0.299f, 0.114f}, [GSV_BT709] = {0.2126f, 0.0722f}, [GSV_BT2020] = {0.2627f, 0.0593f},
        };
        const float kr = weights[in->matrix].kr, kb = weights[in->matrix].kb, kg = 1 - kr - kb;
        const float r_cr = 2 * (1 - kr) * chroma_gain, b_cb = 2 * (1 - kb) * chroma_gain;
        const float g_cr = -r_cr * kr / kg, g_cb = -b_cb * kb / kg;
        put_row(out, r_cr, luma_gain, 0, black - r_cr / 2);
        put_row(out + 8, g_cr, luma_gain, g_cb, black - (g_cr + g_cb) / 2);
        put_row(out + 16, 0, luma_gain, b_cb, black - b_cb / 2);
    }
    out[0] |= ENABLE | UNITS_OF_2048;
    return true;
}
