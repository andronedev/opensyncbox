#include "gsv2002_edid.h"
#include <string.h>

#define BLOCK 128
#define EXTENSION_COUNT 126
#define CTA_TAG 0x02
#define VENDOR_TAG 3
#define EXTENDED_TAG 7
#define EXTENSION_OVERRIDE 0x78
#define HDMI_FORUM_CAPABILITY 0x79

static uint8_t sum(const uint8_t *block)
{
    uint8_t total = 0;
    for (int i = 0; i < BLOCK; i++) total += block[i];
    return total;
}

static void fix_checksum(uint8_t *block)
{
    block[BLOCK - 1] = 0;
    block[BLOCK - 1] = (uint8_t) -sum(block);
}

// Finds a CTA data block by vendor id (extended = 0) or by extended tag. Returns its offset, or 0.
static int find_block(const uint8_t *edid, uint32_t vendor, uint8_t extended)
{
    const uint8_t *cta = edid + BLOCK;
    if (edid[EXTENSION_COUNT] == 0 || cta[0] != CTA_TAG) return 0;
    const int end = cta[2] < BLOCK ? cta[2] : BLOCK - 1;
    for (int at = 4; at < end;) {
        const int tag = cta[at] >> 5, length = cta[at] & 0x1f;
        if (at + length >= end + 1) return 0;
        if (extended != 0) {
            if (tag == EXTENDED_TAG && length >= 1 && cta[at + 1] == extended) return BLOCK + at;
        } else if (tag == VENDOR_TAG && length >= 3) {
            const uint32_t id = cta[at + 1] | cta[at + 2] << 8 | (uint32_t) cta[at + 3] << 16;
            if (id == vendor) return BLOCK + at;
        }
        at += length + 1;
    }
    return 0;
}

static int find_hdmi_forum(const uint8_t *edid)
{
    const int at = find_block(edid, 0xc45dd8, 0);
    return at != 0 ? at : find_block(edid, 0, HDMI_FORUM_CAPABILITY);
}

bool gsv_edid_valid(const uint8_t edid[GSV_EDID_SIZE])
{
    static const uint8_t header[8] = {0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0};
    if (memcmp(edid, header, sizeof(header)) != 0 || sum(edid) != 0) return false;
    return edid[EXTENSION_COUNT] == 0 || sum(edid + BLOCK) == 0;
}

void gsv_edid_limit(uint8_t edid[GSV_EDID_SIZE])
{
    if (edid[EXTENSION_COUNT] == 0) {
        memset(edid + BLOCK, 0, BLOCK);
        return;
    }
    const int override = find_block(edid, 0, EXTENSION_OVERRIDE);
    if (override != 0 && (edid[override] & 0x1f) >= 2) edid[override + 2] = 1;
    const int forum = find_hdmi_forum(edid);
    if (forum != 0 && (edid[forum] & 0x1f) >= 7) edid[forum + 7] &= 0x0f;
    edid[EXTENSION_COUNT] = 1;
    fix_checksum(edid);
    fix_checksum(edid + BLOCK);
}

bool gsv_edid_has_scdc(const uint8_t edid[GSV_EDID_SIZE])
{
    const int forum = find_hdmi_forum(edid);
    return forum != 0 && (edid[forum] & 0x1f) >= 6 && (edid[forum + 6] & 0x80) != 0;
}
