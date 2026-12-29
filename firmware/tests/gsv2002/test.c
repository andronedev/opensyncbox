// Runs the GSV2002 driver against a simulated chip: plain registers, plus the few that react to writes.
#include "gsv2002.h"
#include "gsv2002_color.h"
#include "gsv2002_edid.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t s_reg[0x10000];
static uint32_t s_now;
static bool s_answers = true;
static int s_failures;
static uint8_t s_scdc[256];
static uint8_t s_hdcp2_version;

#define CHECK(condition) do { if (!(condition)) { \
    printf("FAILED %s:%d: %s\n", __func__, __LINE__, #condition); s_failures++; } } while (0)

bool gsv_hal_read(uint16_t reg, uint8_t *data, size_t len)
{
    if (!s_answers) return false;
    memcpy(data, s_reg + reg, len);
    return true;
}

static void store(uint16_t reg, uint8_t value)
{
    const uint8_t page = reg >> 8, offset = (uint8_t) reg;
    const bool latch = page == 0x03;                        // bits 2 and 6 clear bits 0 and 4
    if (latch) {
        if (value & 0x04) s_reg[reg] &= ~0x01;
        if (value & 0x40) s_reg[reg] &= ~0x10;
        return;
    }
    if (reg == 0x7022 && (value & 1)) {                     // transfer with the TV over the data channel
        if (s_reg[0x701e] == 0x75 && s_reg[0x7020] == 0x50) s_reg[0x701d] = s_hdcp2_version;
        if (s_reg[0x701e] == 0xa8) s_scdc[s_reg[0x7020]] = s_reg[0x7021];
        s_reg[0x701c] |= 1;
    }
    if (page >= 0x71 && page < 0x72) return;                // EDID of the TV
    if ((page == 0x60 || page == 0x70) && (offset == 0xc5 || offset == 0xc8)) return;
    s_reg[reg] = value;
}

bool gsv_hal_write(uint16_t reg, const uint8_t *data, size_t len)
{
    if (!s_answers) return false;
    for (size_t i = 0; i < len; i++) store((uint16_t) (reg + i), data[i]);
    return true;
}

void gsv_hal_reset(bool released) { (void) released; }
void gsv_hal_sleep_ms(uint32_t ms) { s_now += ms; }
uint32_t gsv_hal_now_ms(void) { return s_now; }

void gsv_hal_log(const char *format, ...)
{
    if (getenv("VERBOSE") == NULL) return;
    va_list args;
    va_start(args, format);
    printf("  [%u] ", s_now);
    vprintf(format, args);
    printf("\n");
    va_end(args);
}

static void checksum(uint8_t *block)
{
    uint8_t total = 0;
    for (int i = 0; i < 127; i++) total += block[i];
    block[127] = (uint8_t) -total;
}

// An HDMI 2.1 TV: SCDC, 48 Gbit/s FRL and three extension blocks.
static void make_edid(uint8_t edid[256])
{
    static const uint8_t header[8] = {0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0};
    static const uint8_t blocks[] = {
        0x02, 0x03, 0, 0,
        0x65, 0x03, 0x0c, 0x00, 0x10, 0x00,
        0x67, 0xd8, 0x5d, 0xc4, 0x01, 0x78, 0x80, 0x63,
        0xe2, 0x78, 0x03,
    };
    memset(edid, 0, 256);
    memcpy(edid, header, sizeof(header));
    edid[126] = 3;
    memcpy(edid + 128, blocks, sizeof(blocks));
    edid[130] = sizeof(blocks);
    checksum(edid);
    checksum(edid + 128);
}

static void put16(uint16_t reg, unsigned value)
{
    s_reg[reg] = (uint8_t) (value >> 8);
    s_reg[reg + 1] = (uint8_t) value;
}

static void run(uint32_t ms)
{
    for (const uint32_t end = s_now + ms; s_now < end; s_now += 10) gsv_poll();
}

typedef struct {
    unsigned mhz, width, height, total_width, total_lines;
    uint8_t encoding, colorimetry, extended, vic, depth;
} picture_t;

static void plug_tv(void)
{
    s_reg[0x70f1] |= 0x05;
    s_reg[0x70c5] = 0x10;
    make_edid(s_reg + 0x7100);
}

static void send_picture(const picture_t *p)
{
    s_reg[0x0310] = 0x02;
    s_reg[0x2000] = 0xf8;
    s_reg[0x2003] = (uint8_t) (p->depth << 4);
    put16(0x0239, p->mhz * 5);                              // clock divider 0
    s_reg[0x022f] = 0;
    put16(0x200c, p->width);
    put16(0x200e, p->height);
    put16(0x2026, p->total_width);
    put16(0x202e, p->total_lines * 2);
    for (int lane = 0x27; lane <= 0x29; lane++) {           // clean signal on the three lanes
        s_reg[lane << 8 | 0x20] = 0x10;
        s_reg[lane << 8 | 0x92] = 0x2d;
        s_reg[lane << 8 | 0x96] = 0x1c;
        s_reg[lane << 8 | 0x0e] = 1;
    }
    for (uint16_t pll = 0x028c; pll <= 0x02bc; pll += 0x30) {
        s_reg[pll] = 0x81;
        put16(pll + 1, 16);
        s_reg[pll + 3] = 0;
        put16(pll + 4, 0);
        const unsigned code = p->mhz * 5 / 16;
        s_reg[pll + 4] = (uint8_t) (code >> 8);
        s_reg[pll + 5] = (uint8_t) code;
        s_reg[pll + 15] = 0x08;
    }
    s_reg[0x0202] = p->mhz > 340 ? 0x03 : 0;
    s_reg[0x2219] = 0x40;
    static const uint8_t avi_header[3] = {0x82, 0x02, 0x0d};
    memcpy(s_reg + 0x24e0, avi_header, 3);
    s_reg[0x2401] = (uint8_t) (p->encoding << 5);
    s_reg[0x2402] = (uint8_t) (p->colorimetry << 6 | 0x28);
    s_reg[0x2403] = (uint8_t) (p->extended << 4);
    s_reg[0x2404] = p->vic;
}

static void send_hdr(uint8_t transfer)
{
    s_reg[0x2217] |= 0x40;
    s_reg[0x253c] = 1;
    s_reg[0x253d] = 26;
    s_reg[0x2521] = transfer;
}

static void send_vendor(uint8_t a, uint8_t b, uint8_t c)
{
    static const uint8_t header[3] = {0x81, 0x01, 0x1b};
    memcpy(s_reg + 0x24ec, header, 3);
    s_reg[0x2218] |= 0x04;
    s_reg[0x2455] = a;
    s_reg[0x2456] = b;
    s_reg[0x2457] = c;
}

static void power_up(void)
{
    memset(s_reg, 0, sizeof(s_reg));
    memset(s_scdc, 0, sizeof(s_scdc));
    s_reg[0x0291] = 0x88;
    s_reg[0x029c] = 0x20;
    s_answers = true;
    CHECK(gsv_start());
}

static const picture_t s_1080p60 = {148, 1920, 1080, 2200, 1125, 0, 2, 0, 16, 0};
static const picture_t s_2160p60 = {594, 3840, 2160, 4400, 2250, 1, 3, 6, 97, 2};
static const picture_t s_2160p60_420 = {297, 1920, 2160, 2200, 2250, 3, 2, 0, 97, 0};

static void test_no_chip(void)
{
    s_answers = false;
    CHECK(!gsv_start());
}

static void test_edid(void)
{
    uint8_t edid[256];
    make_edid(edid);
    CHECK(gsv_edid_valid(edid));
    CHECK(gsv_edid_has_scdc(edid));
    gsv_edid_limit(edid);
    CHECK(gsv_edid_valid(edid));
    CHECK(edid[126] == 1);
    CHECK(edid[128 + 17] == 0x03);
    CHECK(edid[128 + 20] == 1);
    edid[40] ^= 1;
    CHECK(!gsv_edid_valid(edid));
}

static void test_source_waits_for_tv(void)
{
    power_up();
    s_reg[0x0310] = 0x02;
    run(1000);
    CHECK((s_reg[0x2674] & 1) == 0);
    plug_tv();
    run(1000);
    CHECK((s_reg[0x2674] & 1) == 1);
    CHECK(gsv_edid_valid(s_reg + 0x1000));
}

static void test_1080p(void)
{
    power_up();
    plug_tv();
    send_picture(&s_1080p60);
    run(1500);
    const gsv_status_t *s = gsv_status();
    CHECK(s->active && !s->scaled && s->hdr == GSV_SDR);
    CHECK(s->width == 1920 && s->height == 1080 && s->refresh_hz == 60);
    CHECK((s_reg[0x0105] & 7) == 0);
    CHECK((s_reg[0x70d1] & 0xf0) == 0xf0 && (s_reg[0x60d1] & 0xf0) == 0xf0);
    CHECK(s_scdc[0x20] == 0);
    CHECK(memcmp(s_reg + 0x5222, s_reg + 0x2400, 28) == 0);
}

static void test_2160p60_hdr10(void)
{
    power_up();
    plug_tv();
    send_picture(&s_2160p60);
    send_hdr(2);
    run(1500);
    const gsv_status_t *s = gsv_status();
    CHECK(s->active && s->scaled && s->hdr == GSV_HDR10);
    CHECK(s->width == 3840 && s->height == 2160 && s->refresh_hz == 60);
    CHECK((s_reg[0x0105] & 7) == 2 && (s_reg[0x0105] & 0x38) == 0);
    CHECK(s_reg[0x1266] == 97 && (s_reg[0x0101] & 7) == 3);
    CHECK((s_reg[0x1282] & 7) == 0);                        // built-in timing: without it the capture side stays dark
    CHECK(s_scdc[0x20] == 3 && s_scdc[0x01] == 1);
    CHECK((s_reg[0x70f1] & 0xf0) == 0xf0);
    CHECK(s_reg[0x70d4] == 0x53);
    CHECK((s_reg[0x5053] & 0x0f) == 6 && (s_reg[0x4053] & 0x0f) == 4);
    CHECK(s_reg[0x5059] == 0x87 && s_reg[0x505d] == 2 && (s_reg[0x5051] & 0x40) != 0);
    CHECK(s_reg[0x402c] == 0xab && s_reg[0x402d] == 0x89);  // BT.2020
}

static void test_2160p60_420(void)
{
    power_up();
    plug_tv();
    send_picture(&s_2160p60_420);
    run(1500);
    const gsv_status_t *s = gsv_status();
    CHECK(s->active && s->scaled && s->width == 3840 && s->height == 2160 && s->refresh_hz == 60);
    CHECK(fabsf(s->active_share - 3840.0f / 4400) < 0.001f);
    CHECK((s_reg[0x0101] & 7) == 2 && (s_reg[0x1278] & 0x70) == 0x40);
    CHECK(s_scdc[0x20] == 0);
}

static void test_2160p50(void)
{
    picture_t p = s_2160p60;
    p.total_width = 5280;
    power_up();
    plug_tv();
    send_picture(&p);
    run(1500);
    const gsv_status_t *s = gsv_status();
    CHECK(s->active && s->refresh_hz == 50);
    CHECK(fabsf(s->active_share - 3840.0f / 5280) < 0.001f);    // longer blanking than at 60 Hz
}

static void test_dynamic_hdr(void)
{
    power_up();
    plug_tv();
    send_picture(&s_2160p60);
    send_hdr(2);
    send_vendor(0x8b, 0x84, 0x90);
    run(1500);
    CHECK(gsv_status()->hdr == GSV_HDR10_PLUS);
    s_reg[0x2460] = 0x55;                                   // new metadata reaches the TV
    run(20);
    CHECK(s_reg[0x5203 + 12] == 0x55);
    send_vendor(0x46, 0xd0, 0x00);
    run(20);
    CHECK(gsv_status()->hdr == GSV_DOLBY_VISION);
    s_reg[0x2218] = 0;
    send_hdr(3);
    run(20);
    CHECK(gsv_status()->hdr == GSV_HLG);
    CHECK((s_reg[0x5050] & 0x01) == 0);
}

static void test_encryption(void)
{
    power_up();
    plug_tv();
    send_picture(&s_1080p60);
    s_reg[0x0339] = 0x20;
    run(1500);
    CHECK(gsv_status()->encrypted);
    CHECK((s_reg[0x504e] & 8) != 0 && (s_reg[0x404e] & 8) != 0);    // black until both links are protected
    CHECK((s_reg[0x70b0] & 0x90) == 0x90 && (s_reg[0x60b0] & 0x90) == 0x90);
    s_reg[0x70c8] = s_reg[0x60c8] = 4;
    run(50);
    CHECK((s_reg[0x504e] & 8) == 0 && (s_reg[0x404e] & 8) == 0);
}

// The source may only use HDCP 2.2 when the TV knows it too. Checked again when the TV changes.
static void test_hdcp_version(void)
{
    s_hdcp2_version = 0x04;
    power_up();
    plug_tv();
    send_picture(&s_1080p60);
    run(1500);
    CHECK(gsv_status()->active && (s_reg[0x00bd] & 0x40) == 0);

    s_reg[0x70f1] &= ~0x05;
    run(200);
    s_hdcp2_version = 0;
    plug_tv();
    run(2000);
    CHECK(gsv_status()->active && (s_reg[0x00bd] & 0x40) != 0);

    s_reg[0x70f1] &= ~0x05;
    run(200);
    s_hdcp2_version = 0xff;                                 // nothing answers
    plug_tv();
    run(2000);
    CHECK(gsv_status()->active && (s_reg[0x00bd] & 0x40) != 0);
    s_hdcp2_version = 0;
}

static void test_changes(void)
{
    power_up();
    plug_tv();
    send_picture(&s_1080p60);
    run(1500);
    send_picture(&s_2160p60);
    run(1500);
    CHECK(gsv_status()->active && gsv_status()->scaled && s_scdc[0x20] == 3);
    send_picture(&s_1080p60);
    run(1500);
    CHECK(gsv_status()->active && !gsv_status()->scaled && s_scdc[0x20] == 0);

    s_reg[0x70f1] &= ~0x05;
    run(200);
    CHECK(!gsv_status()->sink && !gsv_status()->active && (s_reg[0x70d1] & 0xf0) == 0);
    plug_tv();
    run(2000);
    CHECK(gsv_status()->sink && gsv_status()->active);

    s_reg[0x0310] = 0;
    run(200);
    CHECK(!gsv_status()->cable && !gsv_status()->active);
    send_picture(&s_1080p60);
    run(2000);
    CHECK(gsv_status()->active);
}

static void test_color(void)
{
    uint8_t c[24];
    CHECK(!gsv_color_coefficients(&(gsv_color_t) {.ycc = false}, c));
    CHECK(gsv_color_coefficients(&(gsv_color_t) {.ycc = true, .matrix = GSV_BT709}, c));
    int row[3][4];
    for (int i = 0; i < 12; i++) {
        const int code = (c[2 * i] << 8 | c[2 * i + 1]) & 0x1fff;
        row[i / 4][i % 4] = code >= 0x1000 ? code - 0x2000 : code;
    }
    for (int i = 0; i < 3; i++) {                           // grey stays grey
        const int grey = (row[i][0] * 128 + row[i][1] * 100 + row[i][2] * 128) / 2048 + row[i][3] * 256 / 2048;
        CHECK(abs(grey - 100) <= 1);
    }
}

int main(void)
{
    test_no_chip();
    test_edid();
    test_source_waits_for_tv();
    test_1080p();
    test_2160p60_hdr10();
    test_2160p60_420();
    test_2160p50();
    test_dynamic_hdr();
    test_encryption();
    test_hdcp_version();
    test_changes();
    test_color();
    printf(s_failures == 0 ? "GSV2002 driver: all tests passed\n" : "GSV2002 driver: %d failures\n", s_failures);
    return s_failures != 0;
}
