#include "gsv2002.h"
#include "gsv2002_color.h"
#include "gsv2002_edid.h"
#include <string.h>

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

#define HPD_LOW_MS 400              // how long the source must see the TV unplugged to read the EDID again
#define SINK_DEBOUNCE_MS 100
#define EDID_RETRY_MS 500
#define FORMAT_SETTLE_MS 60
#define OUTPUT_SETTLE_MS 80
#define CIPHER_DELAY_MS 300
#define CIPHER_RETRY_MS 200
#define CAPTURE_MAX_MHZ 169         // fastest picture the capture converter takes without scaling
#define SCRAMBLING_MHZ 340

// ---------------------------------------------------------------------------------------------- registers

static gsv_status_t s_status;

static uint8_t get(uint16_t reg)
{
    uint8_t value = 0;
    if (!gsv_hal_read(reg, &value, 1)) s_status.bus_errors++;
    return value;
}

static void get_block(uint16_t reg, uint8_t *data, size_t len)
{
    memset(data, 0, len);
    if (!gsv_hal_read(reg, data, len)) s_status.bus_errors++;
}

static void put_block(uint16_t reg, const uint8_t *data, size_t len)
{
    if (!gsv_hal_write(reg, data, len)) s_status.bus_errors++;
}

static void put(uint16_t reg, uint8_t value) { put_block(reg, &value, 1); }

// `value` is already in place under `mask`.
static void set(uint16_t reg, uint8_t mask, uint8_t value)
{
    const uint8_t old = get(reg), new = (old & ~mask) | value;
    if (new != old) put(reg, new);
}

static void pulse(uint16_t reg, uint8_t mask)
{
    const uint8_t idle = get(reg) & ~mask;
    put(reg, idle | mask);
    put(reg, idle);
}

static bool elapsed(uint32_t since, uint32_t ms) { return gsv_hal_now_ms() - since >= ms; }

// ---------------------------------------------------------------------------------------------- state

typedef enum { OUT_WAITING, OUT_SETTLING, OUT_RUNNING } out_state_t;

typedef struct {
    const char *name;
    uint16_t core, packets, link, hdcp;     // register pages
    uint16_t pll;                           // clock measurement block
    uint16_t pll_reset;
    uint16_t audio_overflow;
    uint8_t bit;                            // position of this output in the shared registers
    bool capture;                           // feeds the capture converter: RGB without packets
    out_state_t state;
    uint32_t since;
    uint16_t mhz;
    bool cipher, protected_link, muted;
    uint32_t cipher_since;
} output_t;

static output_t s_capture = {
    .name = "capture", .core = 0x4000, .packets = 0x4200, .link = 0x6000, .hdcp = 0x6200, .pll = 0x028c,
    .pll_reset = 0x0552, .audio_overflow = 0x03e0, .bit = 0, .capture = true,
};
static output_t s_tv = {
    .name = "TV", .core = 0x5000, .packets = 0x5200, .link = 0x7000, .hdcp = 0x7200, .pll = 0x02bc,
    .pll_reset = 0x0582, .audio_overflow = 0x03f0, .bit = 1,
};
static output_t *const s_outputs[] = {&s_capture, &s_tv};

static struct {
    bool hpd;
    uint32_t hpd_since;
    bool clock, aligned, decoding, equalized, hdmi, hdmi_applied;
    uint8_t eq_round;
    uint16_t raw_mhz;                       // link clock
    bool locked, stable;
    uint32_t locked_since;
    uint8_t encoding;                       // 0 RGB, 1 YCbCr 4:2:2, 2 4:4:4, 3 4:2:0
    uint8_t depth;                          // 0 = 8 bits, 1 = 10, 2 = 12
    uint8_t repetition, vic;
} s_in;

static struct {
    bool present, edid_ready, scdc, hdcp2;
    uint32_t since;
} s_sink;

// ---------------------------------------------------------------------------------------------- packets

// Info packets copied from the input to the TV. `header` and `body` are the input registers.
typedef struct {
    uint16_t flag_reg; uint8_t flag;
    uint16_t header, body;
    uint16_t to_header, to_body;            // offsets from the core page of the output
    uint8_t length;                         // with the 3 header bytes
    uint8_t type;                           // forced first byte, 0 = read from the chip
    uint16_t hold;                          // bit that freezes the packet during an update
    uint8_t enable_reg, enable;
    uint8_t period;                         // polls between two reads
} packet_t;

enum { PACKET_AVI, PACKET_AUDIO, PACKET_VENDOR, PACKET_HDR, PACKET_FORUM, PACKET_COUNT = 11 };

static const packet_t s_packets[PACKET_COUNT] = {
    [PACKET_AVI] = {0x2219, 0x40, 0x24e0, 0x2400, 0x021f, 0x0222, 31, 0, 0x0002, 0x50, 0x02, 1},
    [PACKET_AUDIO] = {0x2219, 0x80, 0x24e3, 0x241c, 0x025d, 0x0260, 14, 0, 0x0008, 0x50, 0x08, 5},
    [PACKET_VENDOR] = {0x2218, 0x04, 0x24ec, 0x2454, 0x0200, 0x0203, 31, 0, 0x0001, 0x50, 0x01, 1},
    [PACKET_HDR] = {0x2217, 0x40, 0x253c, 0x2520, 0x0059, 0x005c, 31, 0x87, 0x0400, 0x51, 0x40, 1},
    [PACKET_FORUM] = {0x2217, 0x80, 0x253f, 0x2541, 0x0078, 0x007b, 31, 0x7f, 0x0800, 0x51, 0x80, 1},
    {0x2218, 0x08, 0x24ef, 0x2470, 0x027f, 0x0282, 31, 0, 0x0020, 0x51, 0x08, 10},
    {0x2218, 0x01, 0x24e6, 0x242a, 0x023e, 0x0241, 31, 0, 0x0004, 0x50, 0x04, 10},
    {0x2218, 0x10, 0x24f2, 0x248c, 0x029e, 0x02a1, 31, 0, 0x0040, 0x51, 0x10, 10},
    {0x2218, 0x20, 0x24f5, 0x24a8, 0x02bd, 0x02c0, 31, 0, 0x0080, 0x51, 0x10, 10},
    {0x2218, 0x40, 0x24f8, 0x24c4, 0x02dc, 0x02df, 31, 0, 0x0100, 0x51, 0x20, 10},
    {0x2218, 0x02, 0x24e9, 0x2446, 0x026e, 0x0271, 17, 0, 0x0010, 0x50, 0x10, 10},
};

static struct { bool present, sent; uint8_t data[31]; } s_seen[PACKET_COUNT];
static uint32_t s_polls;

static void hold(const output_t *out, uint16_t bits, bool on)
{
    uint8_t v[2];
    get_block(out->packets | 0xfb, v, 2);
    const uint16_t old = (uint16_t) (v[0] << 8 | v[1]);
    const uint16_t new = on ? old | bits : old & ~bits;
    v[0] = (uint8_t) (new >> 8);
    v[1] = (uint8_t) new;
    put_block(out->packets | 0xfb, v, 2);
}

static void packet_stop(const packet_t *p)
{
    hold(&s_tv, p->hold, false);
    set(s_tv.core | p->enable_reg, p->enable, 0);
}

static void packet_send(const packet_t *p, const uint8_t *data)
{
    hold(&s_tv, p->hold, true);
    put_block(s_tv.core + p->to_header, data, 3);
    put_block(s_tv.core + p->to_body, data + 3, p->length - 3);
    hold(&s_tv, p->hold, false);
    set(s_tv.core | p->enable_reg, p->enable, p->enable);
}

static gsv_hdr_t hdr_mode(void)
{
    if (s_seen[PACKET_VENDOR].present) {
        const uint8_t *v = s_seen[PACKET_VENDOR].data;
        const uint32_t vendor = v[4] | v[5] << 8 | (uint32_t) v[6] << 16;
        if (vendor == 0x00d046 || (vendor == 0x000c03 && v[2] == 0x18)) return GSV_DOLBY_VISION;
        if (vendor == 0x90848b) return GSV_HDR10_PLUS;
    }
    if (s_seen[PACKET_HDR].present) {
        const uint8_t transfer = s_seen[PACKET_HDR].data[4] & 7;
        if (transfer == 2) return GSV_HDR10;
        if (transfer == 3) return GSV_HLG;
    }
    return GSV_SDR;
}

// Reads the packets that are due. Returns true when the picture format they describe changed.
static bool packets_read(void)
{
    uint8_t flags[3];
    bool format_changed = false;
    get_block(0x2217, flags, sizeof(flags));
    for (size_t i = 0; i < PACKET_COUNT; i++) {
        const packet_t *p = &s_packets[i];
        const bool present = s_in.hdmi && (flags[p->flag_reg - 0x2217] & p->flag) != 0;
        if (!present) {
            if (s_seen[i].present) format_changed |= i == PACKET_AVI;
            if (s_seen[i].sent) packet_stop(p);
            memset(&s_seen[i], 0, sizeof(s_seen[i]));
            continue;
        }
        if (s_seen[i].present && s_polls % p->period != 0) continue;
        uint8_t data[31] = {p->type};
        if (p->type != 0) get_block(p->header, data + 1, 2);
        else get_block(p->header, data, 3);
        get_block(p->body, data + 3, p->length - 3);
        if (s_seen[i].present && memcmp(data, s_seen[i].data, p->length) == 0) continue;
        memcpy(s_seen[i].data, data, sizeof(data));
        s_seen[i].present = true;
        s_seen[i].sent = false;
        format_changed |= i == PACKET_AVI;
    }
    return format_changed;
}

static void packets_forward(void)
{
    for (size_t i = 0; i < PACKET_COUNT; i++) {
        if (!s_seen[i].present || s_seen[i].sent) continue;
        packet_send(&s_packets[i], s_seen[i].data);
        s_seen[i].sent = true;
    }
}

// ---------------------------------------------------------------------------------------------- outputs

static void tmds(const output_t *out, bool on)
{
    for (uint8_t lane = 0x10; lane != 0; lane <<= 1) set(out->link | 0xd1, lane, on ? lane : 0);
    put(out->link | 0xf2, on ? 0xff : 0x70);
}

static void cipher_stop(output_t *out)
{
    set(out->link | 0xb0, 0x10, 0);
    set(out->link | 0x97, 0x40, 0x40);
    set(out->link | 0xb0, 0x80, 0);
    set(out->hdcp | 0x0b, 0x02, 0);
    set(out->hdcp | 0x28, 0x01, 0x01);
    set(out->hdcp | 0x00, 0x01, 0);
    set(out->hdcp | 0x28, 0x01, 0);
    out->cipher = out->protected_link = false;
}

// Lets the chip pick HDCP 1.4 or 2.2 from what the receiver supports.
static void cipher_allow(const output_t *out)
{
    set(out->link | 0xb0, 0x10, 0x10);
    set(out->hdcp | 0x0b, 0x02, 0x02);
}

static void cipher_start(output_t *out)
{
    put(out->link | 0x97, get(out->link | 0x97) | 0x80);
    set(out->link | 0xb0, 0x90, 0x90);
    pulse(out->hdcp | 0x0b, 0x80);
    set(out->hdcp | 0x00, 0x01, 0x01);
    set(out->hdcp | 0x0b, 0x02, 0x02);
    out->cipher = true;
    out->cipher_since = gsv_hal_now_ms();
}

static void cipher_retry(output_t *out)
{
    static const uint8_t interval[2] = {0x01, 0x4a};
    set(out->hdcp | 0x28, 0x01, 0x01);
    pulse(out->hdcp | 0x0b, 0x80);
    put_block(out->hdcp | 0x06, interval, 2);
    set(out->hdcp | 0x28, 0x01, 0);
    put(out->link | 0x97, get(out->link | 0x97) | 0x80);
    out->cipher_since = gsv_hal_now_ms();
}

static void output_mute(output_t *out, bool on)
{
    set(out->core | 0x4e, 0x08, on ? 0x08 : 0);
    out->muted = on;
}

static void output_hdmi_mode(const output_t *out)
{
    set(out->core | 0xa5, 0xc0, !out->capture && s_in.hdmi ? 0xc0 : 0x80);
}

static void output_reset(output_t *out)
{
    static const uint8_t none[2] = {0, 0}, interval[2] = {0x01, 0x4a};
    cipher_stop(out);
    cipher_allow(out);
    tmds(out, false);
    set(out->link | 0x01, 0x01, 0);
    set(out->link | 0x02, 0x01, !out->capture && s_sink.scdc ? 0x01 : 0);
    set(out->link | 0x01, 0x02, 0x02);
    set(out->link | 0x02, 0x02, 0);
    output_hdmi_mode(out);
    put(out->core | 0x53, 0x04);
    put(out->core | 0x23, 0x80);
    put(out->core | 0x20, 0x00);
    put(out->core | 0x21, 0x00);
    put(out->core | 0x00, 0x00);
    put(out->core | 0x50, 0x00);
    put(out->core | 0x51, 0x00);
    set(out->core | 0x2b, 0x80, 0);
    put(out->core | 0x1a, 0xb0);
    put_block(out->packets | 0xfb, none, 2);
    set(out->hdcp | 0x0b, 0x40, 0x40);
    put(out->link | 0x02, 0x00);
    put(out->link | 0x03, 0x00);
    set(out->hdcp | 0x08, 0x01, 0x01);
    set(out->hdcp | 0x28, 0x01, 0x01);
    put_block(out->hdcp | 0x06, interval, 2);
    set(out->hdcp | 0x5d, 0x03, 0x03);
    set(0x0002, (uint8_t) (0x10 << out->bit), 0);
    out->state = OUT_WAITING;
    if (!out->capture) for (size_t i = 0; i < PACKET_COUNT; i++) s_seen[i].sent = false;
}

static void output_color(const output_t *out)
{
    static const uint8_t encodings[4] = {0x00, 0xc0, 0x40, 0x40};
    const uint8_t *avi = s_seen[PACKET_AVI].data;           // header, checksum, then data bytes 1-5
    const bool scaled = out->capture && s_status.scaled;
    const bool ycc = s_in.encoding != 0;
    const uint8_t repetition = s_in.repetition < 4 ? s_in.repetition : 0;

    set(out->core | 0x20, 0xf8, (ycc ? 0x08 : 0) | (s_in.encoding == 1 && !scaled ? 0x10 : 0));
    set(out->core | 0x21, 0xc0, out->capture ? 0 : encodings[s_in.encoding]);
    set(out->core | 0x22, 0x02, (avi[5] >> 4 & 3) == 2 ? 0x02 : 0);
    set(out->core | 0x23, 0xfc, (uint8_t) (0x80 | repetition << 4 | repetition << 2));
    set(out->core | 0x53, 0x0f, out->capture ? 4 : 4 + s_in.depth);

    uint8_t coefficients[24];
    bool convert = false;
    if (out->capture) {
        const uint8_t colorimetry = avi[5] >> 6, extended = avi[6] >> 4 & 7;
        gsv_color_t color = {.ycc = ycc, .matrix = s_status.height >= 720 ? GSV_BT709 : GSV_BT601};
        if (colorimetry == 1) color.matrix = GSV_BT601;
        else if (colorimetry == 2) color.matrix = GSV_BT709;
        else if (colorimetry == 3) {
            color.matrix = extended == 1 ? GSV_BT709 : extended == 5 || extended == 6 ? GSV_BT2020 : GSV_BT601;
        }
        const uint8_t rgb_range = avi[6] >> 2 & 3;
        color.full_range = ycc ? avi[8] >> 6 == 1 : rgb_range == 2 || (rgb_range == 0 && s_in.vic <= 1);
        convert = gsv_color_coefficients(&color, coefficients);
    }
    if (convert) {
        put_block(out->core | 0x2c, coefficients, sizeof(coefficients));
        set(out->core | 0x2b, 0xe0, 0xa0);
    } else {
        set(out->core | 0x2b, 0x80, 0);
    }
}

// Moves one byte over the display data channel of the TV. Bit 0 of `device` selects a read.
static bool sink_transfer(uint8_t device, uint8_t offset)
{
    put(s_tv.link | 0x1e, device);
    put(s_tv.link | 0x20, offset);
    put(s_tv.link | 0x22, get(s_tv.link | 0x22) | 0x01);    // written even when already set: it starts the transfer
    for (int i = 0; i < 24; i++) {
        if ((get(s_tv.link | 0x1c) & 0x01) != 0) return true;
        gsv_hal_sleep_ms(1);
    }
    return false;
}

static void sink_write(uint8_t device, uint8_t offset, uint8_t value)
{
    put(s_tv.link | 0x21, value);
    sink_transfer(device, offset);
}

static bool sink_has_hdcp2(void)
{
    for (int attempt = 0; attempt < 3; attempt++) {
        if (sink_transfer(0x75, 0x50)) return get(s_tv.link | 0x1d) == 0x04;    // HDCP2Version
    }
    return false;
}

static void output_enable(output_t *out, bool scrambling)
{
    const uint8_t drive[3][3] = {{0xf0, 0x40, 12}, {0xfe, 0x23, 13}, {0xf0, 0x53, 15}};
    const uint8_t *d = drive[out->mhz > SCRAMBLING_MHZ ? 2 : out->mhz > 250 ? 1 : 0];
    put(out->link | 0xd1, d[0]);
    put(out->link | 0xd4, d[1]);
    set(out->link | 0xd5, 0x3c, (uint8_t) (d[2] << 2));
    pulse(out->hdcp | 0x28, 0x01);
    set(out->link | 0x02, 0x01, 0);
    if (!out->capture && s_sink.scdc) {
        tmds(out, false);
        sink_write(0xa8, 0x01, 0x01);
        sink_write(0xa8, 0x20, scrambling ? 0x03 : 0x00);
    }
    tmds(out, true);
    pulse(out->pll - 6, 0x01);
}

static bool output_measure(output_t *out)
{
    uint8_t v[8];                           // lock and divider, multiplier, exponent, clock
    get_block(out->pll, v, sizeof(v));
    const bool locked = out->state == OUT_RUNNING ? (get(out->pll + 0x0f) & 0x08) != 0 : (v[0] & 0x80) != 0;
    if (!locked || (v[0] & 0x1f) == 0) return false;
    const uint32_t clock = (uint32_t) (v[4] & 3) << 8 | v[5];
    out->mhz = (uint16_t) (clock / (v[0] & 0x1f) * ((v[1] & 7) << 8 | v[2]) / (5u << (v[3] & 7)));
    return true;
}

// Restarts a PLL whose two counters have drifted apart.
static void pll_check(uint16_t counters, uint16_t reset)
{
    uint8_t v[6];
    get_block(counters, v, sizeof(v));
    const int32_t a = (v[0] & 3) << 16 | v[1] << 8 | v[2], b = (v[3] & 3) << 16 | v[4] << 8 | v[5];
    if (a - b > 10 || b - a > 10) pulse(reset, 0x40);
}

static void output_cipher(output_t *out)
{
    if (!s_status.encrypted) {
        if (out->cipher) {
            cipher_stop(out);
            cipher_allow(out);
        }
        if (out->muted) output_mute(out, false);
        return;
    }
    if (!out->cipher) {
        if (elapsed(out->since, CIPHER_DELAY_MS)) cipher_start(out);
        return;
    }
    const uint8_t state = get(out->link | 0xc8) & 0x0f, hdcp2 = get(out->hdcp | 0x14);
    const bool running = state == 4 || (state == 6 && hdcp2 == 0x80);
    const bool failed = (get(out->link | 0xc5) & 0x80) != 0 || get(out->hdcp | 0x0d) != 0 || get(out->hdcp | 0x0e) != 0;
    if (running != out->protected_link) {
        out->protected_link = running;
        if (running) gsv_hal_log("%s: HDCP %s running", out->name, state == 4 ? "1.4" : "2.2");
    }
    if (out->muted != !running) output_mute(out, !running);
    if (failed && elapsed(out->cipher_since, CIPHER_RETRY_MS)) cipher_retry(out);
}

static void output_poll(output_t *out)
{
    const bool wanted = s_in.stable && (out->capture || s_sink.edid_ready);
    const uint16_t before = out->mhz;
    const bool locked = wanted && output_measure(out);
    if (!wanted) {
        if (out->state != OUT_WAITING) output_reset(out);
        return;
    }
    const int drift = (int) out->mhz - before;
    if (!locked || (out->state == OUT_RUNNING && (drift > 3 || drift < -3))) {
        if (out->state != OUT_WAITING) {
            gsv_hal_log("%s: clock lost", out->name);
            output_reset(out);
        }
        if (!locked) pll_check(out->pll + 7, out->pll_reset);
        return;
    }
    const bool scrambling = (get(0x0202) & 0x01 << out->bit) != 0;
    if (out->state == OUT_WAITING) {
        out->state = OUT_SETTLING;
        out->since = gsv_hal_now_ms();
        output_hdmi_mode(out);
        output_color(out);
        set(out->link | 0x03, 0x01, 0x01);
        pulse(out->core | 0xa6, 0x20);
        pulse(out->core | 0x4f, 0x01);
        set(out->link | 0xf4, 0x10, 0);
        set(out->link | 0xf4, 0x10, 0x10);
    }
    const uint8_t scramble = scrambling ? 0xa0 : 0;
    if ((get(out->link | 0xf1) & 0xa0) != scramble) set(out->link | 0xf1, 0xf0, 0x50 | scramble);
    if (out->state == OUT_SETTLING && elapsed(out->since, OUTPUT_SETTLE_MS)) {
        output_enable(out, scrambling);
        out->state = OUT_RUNNING;
        out->since = gsv_hal_now_ms();
        gsv_hal_log("%s: on, %u MHz%s", out->name, out->mhz, scrambling ? ", scrambled" : "");
    }
    if (out->state == OUT_RUNNING) output_cipher(out);
}

// ---------------------------------------------------------------------------------------------- audio

static void audio_restart(void)
{
    set(0x207a, 0x02, 0x02);
    set(0x207a, 0x01, 0x01);
}

// Configures the audio path from the kind of samples the source sends.
static void audio_update(bool force)
{
    static uint8_t last[8];
    const uint8_t kinds = get(0x2219) & 0x3c;               // bit 2 PCM, 3 one-bit, 4 high bit rate, 5 DST
    const uint8_t type = kinds & 0x04 ? 0 : kinds & 0x08 ? 2 : kinds & 0x10 ? 4 : kinds & 0x20 ? 3 : 0xff;
    const bool multichannel = (get(0x2000) & 0x02) != 0;
    uint8_t now[8] = {type, multichannel}, n[3], status[5];
    get_block(0x2009, n, 3);
    n[0] &= 0x0f;
    get_block(0x2236, status, 5);
    memcpy(now + 2, n, 3);
    now[5] = status[3] & 0x0f;
    now[6] = status[0];
    now[7] = s_seen[PACKET_AUDIO].present ? (s_seen[PACKET_AUDIO].data[4] & 7) + 1 : 2;
    if (!force && memcmp(now, last, sizeof(now)) == 0) return;
    memcpy(last, now, sizeof(now));

    set(0x2264, 0x40, type == 3 ? 0 : 0x40);
    set(0x2262, 0x80, type == 2 || type == 4 ? 0 : 0x80);
    const uint8_t slots = get(0x2265) & 0x3f;
    uint8_t lines = multichannel && slots > 0 ? (slots - 1) >> 1 : type == 4;
    if (multichannel && type >= 2 && type <= 4) lines = 3;
    set(0x2287, 0x18, (uint8_t) ((lines & 3) << 3));
    if (type != 0xff) {
        set(0x2203, 0x80, 0x80);
        set(0x2201, 0x1e, 0x0c | (type == 2 ? 0x10 : 0));
        pulse(0x223f, 0x20);
    }

    const uint16_t core = s_tv.core;
    if (type == 0xff) {
        set(core | 0x51, 0x03, 0);
        return;
    }
    uint8_t groups = 15, per_group = 3, samples = 2, channels = 8, map = 0;
    if (type == 2) {
        channels = now[7];
        per_group = multichannel ? 3 : 1;
        samples = channels / (per_group + 1);
        map = channels == 2 ? 0x03 : channels == 4 ? 0x0f : channels == 6 ? 0x3f : 0xff;
        groups = 0;
    } else if (type == 3) {
        set(core | 0x02, 0x03, 0);
        pulse(core | 0x10, 0x40);
    }
    const uint8_t mapping[4] = {0, 0, 0, map};
    set(core | 0x01, 0x40, type == 1 ? 0 : 0x40);
    set(core | 0x00, 0xfe, (uint8_t) (type << 5));
    set(core | 0x02, 0x3c, (uint8_t) (groups << 2));
    set(core | 0x01, 0x80, 0);
    set(core | 0xb0, 0x0c, (uint8_t) (per_group << 2));
    set(core | 0xb3, 0x3f, samples);
    set(core | 0xb4, 0x3f, channels);
    put_block(core | 0xda, mapping, 4);

    set(core | 0x15, 0x3f, status[0] & 0x3f);
    put(core | 0x16, status[1]);
    set(core | 0x17, 0x0f, status[2] & 0x0f);
    set(core | 0x19, 0x0f, status[4] & 0x0f);
    set(core | 0x18, 0x0f, status[3] & 0x0f);
    set(core | 0x1a, 0x60, multichannel ? 0x40 : 0);
    put(core | 0x05, n[0]);
    put(core | 0x06, n[1]);
    set(core | 0x07, 0xff, n[2]);
    const uint8_t sequence = get(s_tv.packets | 0x64);
    put(s_tv.packets | 0x64, sequence + 1);
    put(s_tv.packets | 0x64, sequence);
    set(core | 0x51, 0x03, 0x03);
}

static void audio_poll(void)
{
    // Change latches: bits 0 and 4 report, bits 2 and 6 acknowledge.
    static const struct { uint16_t reg; uint8_t mask; bool restart; } latches[] = {
        {0x0336, 0x01, true}, {0x0337, 0x11, false}, {0x0355, 0x30, true}, {0x0356, 0x30, true},
        {0x0357, 0x03, true}, {0x0359, 0x10, false}, {0x035a, 0x30, false},
    };
    bool restart = false, changed = false;
    for (size_t i = 0; i < COUNT(latches); i++) {
        const uint8_t v = get(latches[i].reg), hit = v & latches[i].mask;
        if (hit == 0) continue;
        put(latches[i].reg, v | (hit & 0x0f ? 0x04 : 0) | (hit & 0xf0 ? 0x40 : 0));
        if (latches[i].restart) restart = true;
        else changed = true;
    }
    if (restart) audio_restart();
    if ((get(0x207a) & 0x01) != 0) {
        set(0x207a, 0x02, 0);
        set(0x207a, 0x01, 0);
        pulse(0x225a, 0x04);
        return;
    }
    if (!s_in.hdmi || (get(0x2204) & 0x01) == 0) return;
    if (s_tv.state == OUT_WAITING) return;
    audio_update(changed || (s_tv.state == OUT_SETTLING));
    const uint8_t overflow = get(s_tv.audio_overflow);
    if ((overflow & 0x02) != 0) {
        const uint8_t sequence = get(s_tv.packets | 0x64);
        put(s_tv.packets | 0x64, sequence + 1);
        put(s_tv.packets | 0x64, sequence);
        put(s_tv.audio_overflow, overflow | 0x04);
    }
}

// ---------------------------------------------------------------------------------------------- input

static void eq_apply(bool adaptive, bool strong)
{
    uint8_t gain[4] = {0x81, strong ? 0x07 : 0x81, 0x81, 0x81}, steps = 0x01;
    if (!adaptive) {
        const uint16_t mhz = s_status.tmds_mhz;
        gain[0] = mhz < 60 ? 0 : 3;
        gain[1] = mhz < 250 ? 7 : 0x81;
        gain[2] = 1;
        gain[3] = mhz < 470 ? 1 : 0x81;
        steps = mhz < 60 ? 0x01 : mhz < 170 ? 0x03 : 0x0f;
        put(0x20d9, 0x00);
    } else {
        uint8_t current[4];
        get_block(0x270c, current, 4);
        if (memcmp(current, gain, 4) == 0) put(0x20d9, get(0x20d9) == 0xf0 ? 0xa0 : 0xf0);
    }
    put(0x273f, 0x22);
    put(0x2703, 0x03);
    put(0x273f, 0x32);
    put_block(0x270c, gain, 4);
    put(0x2761, steps);
    put(0x273f, 0x33);
    set(0x01ce, 0x10, 0);
    set(0x01ce, 0x10, 0x10);
    s_in.eq_round = 1;
}

static void eq_restart(void)
{
    s_in.eq_round = 0;
    s_in.equalized = false;
    eq_apply(false, false);
}

static void eq_accept(void)
{
    const uint8_t v = get(0x0338);
    put(0x0338, v | 0x04);
    put(0x0338, v | 0x44);
}

// Checks the eye of the three data lanes and tries another setting when one is too narrow.
static void eq_poll(void)
{
    if (s_in.equalized) return;
    if (s_in.eq_round >= 2) {
        eq_accept();
        s_in.equalized = true;
        return;
    }
    if (s_in.eq_round == 0) {
        eq_apply(false, false);
        return;
    }
    bool retry = false, strong = false;
    int good = 0;
    for (uint16_t lane = 0x2700; lane <= 0x2900; lane += 0x100) {
        if (get(lane | 0x20) != 0x10) {                     // still measuring
            if ((get(0x00b6) & 0x01) == 0) {
                set(0x00b6, 0x01, 0x01);
                retry = true;
            }
            break;
        }
        uint8_t v[2];
        get_block(lane | 0x92, v, 2);
        const uint16_t score = (uint16_t) (v[0] << 8 | v[1]);
        const uint8_t width = get(lane | 0x96), pattern = get(lane | 0x0e);
        if (get(lane | 0x3a) == 1) {
            if (pattern == 0x81 && (get(0x00b6) & 0x01) != 0) {
                set(0x00b6, 0x01, 0);
                return;
            }
            retry = true;
        } else if (pattern == 1 ? score > 3000 && width > 12 : score > 1200 && width > 8) {
            good++;
        } else {
            strong = pattern == 1;
            retry = true;
        }
        if (retry) break;
    }
    if (good == 3) {
        set(0x2022, 0x04, 0x04);
        pulse(0x2248, 0x80);
        s_in.eq_round = 2;
        eq_accept();
        s_in.equalized = true;
    } else if (retry) {
        if ((get(0x033a) & 0x02) != 0) pulse(0x2115, 0x01);  // HDCP 2.2 starts again with the new settings
        eq_apply(true, strong);
    }
}

static void input_unlock(void)
{
    if (!s_in.locked) return;
    s_in.locked = s_in.stable = false;
    s_status.active = s_status.encrypted = false;
    s_status.hdr = GSV_SDR;
    set(0x2107, 0x01, 0x01);
    for (size_t i = 0; i < PACKET_COUNT; i++) {
        if (s_seen[i].sent) packet_stop(&s_packets[i]);
    }
    memset(s_seen, 0, sizeof(s_seen));
    for (size_t i = 0; i < COUNT(s_outputs); i++) output_reset(s_outputs[i]);
    gsv_hal_log("input: signal lost");
}

static void input_hpd(bool on)
{
    if (on) {
        set(0x2674, 0x01, 0x01);
        set(0x00be, 0x01, 0x01);
        set(0x0570, 0x02, 0x02);
        put(0x00bb, 0x01);
        put(0x00b2, 0x01);
        put(0x00b5, 0x03);
        put(0x00b6, 0x03);
    } else {
        input_unlock();
        set(0x2674, 0x01, 0);
        if (s_status.cable) pulse(0x20be, 0x10);
        else pulse(0x211c, 0x01);
        set(0x00be, 0x01, 0);
        set(0x0570, 0x02, 0);
        set(0x00b2, 0x01, 0);
        set(0x00bb, 0x01, 0);
        set(0x00b5, 0x01, 0);
        set(0x00b6, 0x01, 0);
    }
    s_in.hpd = on;
    s_in.hpd_since = gsv_hal_now_ms();
    s_in.eq_round = 0;
    s_in.equalized = false;
    s_in.raw_mhz = 0;
}

static void input_signal(void)
{
    uint8_t clock[2];
    get_block(0x0239, clock, 2);
    const uint16_t mhz = (uint16_t) (((clock[0] & 0x0f) << 8 | clock[1]) / (5u << (get(0x022f) & 7)));
    const int drift = (int) mhz - s_in.raw_mhz;
    const bool new_clock = drift > 5 || drift < -5;
    s_status.tmds_mhz = s_in.raw_mhz = mhz;

    const uint8_t v = get(0x2000);
    s_in.clock = (v & 0x80) != 0;
    s_in.aligned = (v & 0x08) != 0;
    s_in.decoding = (v & 0x10) != 0;
    if (!s_in.clock) pll_check(0x0233, 0x0562);

    const uint8_t pll = get(0x0311);
    const bool unlocked = (pll & 0x01) != 0;
    if (unlocked) {
        put(0x0311, pll | 0x04);
        s_in.clock = s_in.equalized = false;
    }
    const uint8_t loss = get(0x0338);
    const bool align_lost = (loss & 0x01) != 0;
    bool decode_lost = (loss & 0x10) != 0;
    if (s_in.aligned && (!s_in.decoding || (decode_lost && !align_lost))) {
        // Good packets prove that the data is decoded even when the flag says otherwise.
        if ((get(0x2217) & 0x80) != 0 || (get(0x2218) & 0x01) != 0) {
            decode_lost = false;
            s_in.decoding = true;
        }
    }
    if (align_lost || decode_lost) {
        s_in.aligned = s_in.decoding = false;
        put(0x0338, loss | 0x04);
        put(0x0338, get(0x0338) | 0x40);
    }
    if (new_clock || mhz <= 10) s_in.clock = s_in.aligned = s_in.decoding = s_in.equalized = false;
    if (unlocked || (new_clock && mhz > 10)) eq_restart();

    s_in.hdmi = (v & 0x20) != 0;

    if (!s_in.clock) {
        input_unlock();
    } else if (!(s_in.aligned && s_in.decoding && s_in.equalized)) {
        input_unlock();
        eq_poll();
    } else if (!s_in.locked) {
        pulse(0x225a, 0x04);
        set(0x225a, 0x02, 0x02);
        set(0x2107, 0x01, 0);
        s_in.locked = true;
        s_in.locked_since = gsv_hal_now_ms();
    }
}

static uint8_t capture_vic(void)
{
    static const uint8_t scaled[][2] = {
        {93, 93}, {94, 94}, {95, 95}, {96, 96}, {97, 97}, {98, 98}, {99, 99}, {100, 100}, {101, 101}, {102, 102},
        {103, 93}, {104, 94}, {105, 95}, {106, 96}, {107, 97}, {114, 93}, {115, 98}, {116, 93},
        {117, 96}, {118, 97}, {119, 96}, {120, 97}, {218, 101}, {219, 102},
    };
    for (size_t i = 0; i < COUNT(scaled); i++) if (scaled[i][0] == s_in.vic) return scaled[i][1];
    if (s_status.height != 2160 || s_status.width < 3840) return 0;
    const uint8_t hz = s_status.refresh_hz, first = s_status.width > 3840 ? 98 : 93;
    return first + (hz >= 55 ? 4 : hz >= 45 ? 3 : hz >= 28 ? 2 : hz == 25 ? 1 : 0);
}

// Copies the measured timing to the scaler block, for formats it does not know.
static void scaler_timing(void)
{
    static const struct { uint8_t from, to, mask, shift; bool horizontal; } fields[] = {
        {0x0c, 0x54, 0x1f, 0, true}, {0x26, 0x52, 0x3f, 0, true}, {0x28, 0x56, 0x1f, 0, true},
        {0x2a, 0x58, 0x1f, 0, true}, {0x2c, 0x5a, 0x1f, 0, true}, {0x2e, 0x5c, 0x3f, 1, false},
        {0x0e, 0x5e, 0x1f, 0, false}, {0x32, 0x60, 0x3f, 1, false}, {0x36, 0x62, 0x3f, 1, false},
        {0x3a, 0x64, 0x3f, 1, false},
    };
    for (size_t i = 0; i < COUNT(fields); i++) {
        uint8_t v[2];
        get_block(0x2000 | fields[i].from, v, 2);
        uint16_t value = (uint16_t) ((v[0] & fields[i].mask) << 8 | v[1]);
        if (fields[i].horizontal && s_in.encoding == 3) value *= 2;
        value = (uint16_t) (value + fields[i].shift) >> fields[i].shift;
        get_block(0x1200 | fields[i].to, v, 2);
        v[0] = (v[0] & 0xe0) | (value >> 8 & 0x1f);
        v[1] = (uint8_t) value;
        put_block(0x1200 | fields[i].to, v, 2);
    }
}

static void capture_route(void)
{
    const bool scale = s_in.raw_mhz > CAPTURE_MAX_MHZ;
    s_status.scaled = scale;
    if (!scale) {
        set(0x0105, 0x07, 0);
        set(0x0101, 0x07, 4);
        return;
    }
    const bool halved = s_in.encoding == 3;
    const uint8_t vic = capture_vic();
    set(0x0104, 0x07, 0);
    set(0x0105, 0x07, 2);
    set(0x0101, 0x08, 0x08);
    put(0x1266, vic);
    if (vic == 0) scaler_timing();
    set(0x1282, 0x07, vic == 0 ? 0x03 : 0);                 // timing measured above, or built in for this VIC
    set(0x0101, 0x07, halved ? 2 : 3);
    set(0x1278, 0x77, halved ? 0x40 : 0);
}

static uint16_t field(uint8_t reg, uint8_t mask)
{
    uint8_t v[2];
    get_block(0x2000 | reg, v, 2);
    return (uint16_t) ((v[0] & mask) << 8 | v[1]);
}

static void input_format(void)
{
    const uint8_t *avi = s_seen[PACKET_AVI].data, *vendor = s_seen[PACKET_VENDOR].data;
    const uint8_t mode = get(0x2003), sync = get(0x200c);
    s_in.repetition = mode & 0x0f;
    s_in.depth = mode >> 4 & 3;
    if (s_in.depth == 3) s_in.depth = 0;
    s_in.encoding = avi[4] >> 5 & 3;
    s_in.vic = avi[7];
    if (vendor[4] == 0x03 && vendor[5] == 0x0c && vendor[6] == 0 && (vendor[7] & 0xe0) == 0x20) {
        const uint8_t vics[5] = {0, 95, 94, 93, 98};        // the four 4K formats of HDMI 1.4
        if (vendor[8] < COUNT(vics) && vendor[8] != 0) s_in.vic = vics[vendor[8]];
    }

    const uint16_t total_width = field(0x26, 0x3f), total_height = field(0x2e, 0x3f) / 2;
    uint32_t khz = s_in.raw_mhz * 1000u;
    if (s_in.encoding != 1 && s_in.depth == 1) khz = khz * 4 / 5;
    if (s_in.encoding != 1 && s_in.depth == 2) khz = khz * 2 / 3;
    s_status.interlaced = (sync & 0x20) != 0;
    const uint16_t active_width = field(0x0c, 0x1f);
    s_status.active_share = total_width != 0 ? (float) active_width / total_width : 0;
    s_status.width = (uint16_t) (active_width << (s_in.encoding == 3));
    s_status.height = (uint16_t) (field(0x0e, 0x1f) << s_status.interlaced);
    const uint32_t pixels = (uint32_t) total_width * total_height;
    s_status.refresh_hz = pixels != 0 ? (uint8_t) ((khz * 1000ull + pixels / 2) / pixels) : 0;

    for (size_t i = 0; i < COUNT(s_outputs); i++) {         // sync polarity
        set(s_outputs[i]->core | 0x1f, 0x03, (sync & 0x80 ? 0 : 2) | (sync & 0x40 ? 0 : 1));
    }
    gsv_hal_log("input: %ux%u%c%u, %u MHz, %s, %d bits, VIC %u", s_status.width, s_status.height,
                s_status.interlaced ? 'i' : 'p', s_status.refresh_hz, s_in.raw_mhz,
                (const char *const[]) {"RGB", "4:2:2", "4:4:4", "4:2:0"}[s_in.encoding], 8 + 2 * s_in.depth, s_in.vic);
}

static void input_encryption(void)
{
    const uint8_t v = get(0x0339), latch = get(0x035f);
    if ((v & 0x10) != 0) put(0x0339, v | 0x40);
    if ((latch & 0x01) != 0) put(0x035f, latch | 0x04);
    const bool encrypted = (v & 0x20) != 0;
    if (encrypted != s_status.encrypted) {
        gsv_hal_log("input: %s", !encrypted ? "not encrypted" : (get(0x033a) & 0x02) != 0 ? "HDCP 2.2" : "HDCP 1.4");
    }
    s_status.encrypted = encrypted;
}

static void input_mute(void)
{
    const bool mute = (get(0x0336) & 0x20) != 0;
    set(s_tv.core | 0x52, 0xc0, mute ? 0x40 : 0x80);
    set(s_tv.core | 0x51, 0x04, (get(0x2217) & 0x01) != 0 ? 0x04 : 0);
}

static void input_poll(void)
{
    const bool cable = (get(0x0310) & 0x02) != 0;
    if (cable != s_status.cable) {
        s_status.cable = cable;
        gsv_hal_log("input: cable %s", cable ? "in" : "out");
        input_hpd(false);
    }
    if (!s_in.hpd) {
        if (cable && s_sink.edid_ready && elapsed(s_in.hpd_since, HPD_LOW_MS)) input_hpd(true);
        return;
    }
    input_signal();
    if (!s_in.locked || !elapsed(s_in.locked_since, FORMAT_SETTLE_MS)) return;

    bool changed = packets_read();
    if (s_in.stable && s_in.hdmi != s_in.hdmi_applied) {
        for (size_t i = 0; i < COUNT(s_outputs); i++) output_hdmi_mode(s_outputs[i]);
        changed = true;
    }
    s_in.hdmi_applied = s_in.hdmi;
    if (!s_in.stable || changed) {
        input_format();
        capture_route();
        for (size_t i = 0; i < COUNT(s_outputs); i++) output_color(s_outputs[i]);
        s_in.stable = true;
    }
    s_status.hdr = hdr_mode();
    s_status.active = true;
    input_encryption();
    input_mute();
}

// ---------------------------------------------------------------------------------------------- TV

static void sink_edid_restart(void)
{
    put(s_tv.link | 0xc4, 0x00);
    set(s_tv.link | 0xc9, 0x0f, 0x0f);
    set(s_tv.link | 0xc9, 0x10, 0);
    set(s_tv.link | 0xc9, 0x10, 0x10);
    s_sink.since = gsv_hal_now_ms();
}

static void input_write_edid(const uint8_t *edid)
{
    static const uint8_t no_address[6] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
    set(0x267a, 0x73, 0);
    put_block(0x1000, edid, 128);
    put_block(0x1080, edid + 128, 128);
    set(0x2670, 0x07, 0);
    put(0x2671, 0x01);
    set(0x267e, 0x07, 0);
    put(0x267f, 0x01);
    put_block(0x2652, no_address, sizeof(no_address));
    set(0x267d, 0x01, 0);
    set(0x2677, 0x04, 0x04);
    set(0x00bd, 0x40, s_sink.hdcp2 ? 0 : 0x40);             // 1.4 only, or whatever the source prefers
}

static void sink_poll(void)
{
    const uint8_t latch = get(0x0395);
    const bool dropped = (latch & 0x10) != 0;
    if (dropped) put(0x0395, latch | 0x40);
    const bool present = !dropped && (get(s_tv.link | 0xf1) & 0x01) != 0;

    if (present != s_sink.present) {
        s_sink.present = present;
        s_sink.since = gsv_hal_now_ms();
        if (!present) {
            gsv_hal_log("TV: unplugged");
            s_sink.edid_ready = s_sink.scdc = s_sink.hdcp2 = s_status.sink = false;
            input_hpd(false);
            output_reset(&s_tv);
            sink_edid_restart();
        }
        set(s_tv.link | 0xef, 0x03, 0);
        return;
    }
    if (!present || s_sink.edid_ready || !elapsed(s_sink.since, SINK_DEBOUNCE_MS)) return;
    if ((get(s_tv.link | 0xc5) & 0x10) == 0) {
        if (elapsed(s_sink.since, EDID_RETRY_MS)) sink_edid_restart();
        return;
    }
    uint8_t edid[GSV_EDID_SIZE];
    get_block(0x7100, edid, 128);
    get_block(0x7180, edid + 128, 128);
    if (!gsv_edid_valid(edid)) {
        gsv_hal_log("TV: bad EDID, reading it again");
        sink_edid_restart();
        return;
    }
    s_sink.scdc = gsv_edid_has_scdc(edid);
    s_sink.hdcp2 = sink_has_hdcp2();
    gsv_edid_limit(edid);
    input_hpd(false);
    input_write_edid(edid);
    s_sink.edid_ready = s_status.sink = true;
    gsv_hal_log("TV: EDID copied to the input%s, HDCP %s", s_sink.scdc ? ", HDMI 2.0" : "",
                s_sink.hdcp2 ? "2.2" : "1.4");
}

// ---------------------------------------------------------------------------------------------- start

typedef struct { uint16_t reg; uint8_t value; } setting_t;

static bool memory_pll_start(void)
{
    const uint8_t source = get(0x0105) & 0x07;
    set(0x0105, 0x07, 4);
    bool good = false;
    for (int attempt = 0; attempt < 20 && !good; attempt++) {
        for (int i = 0; i < 100 && get(0x029c) != 0x20; i++) gsv_hal_sleep_ms(1);
        const uint8_t ratio = get(0x0291);
        good = ratio >= 0x81 && ratio <= 0x95;
        if (!good) {
            put(0x01c5, 0xcc);
            put(0x01c6, 0x01);
            put(0x01c5, 0x0c);
        }
    }
    set(0x0105, 0x07, source);
    return good;
}

bool gsv_start(void)
{
    static const setting_t power_up[] = {
#include "gsv2002_init.inc"
    };
    static const setting_t equalizer[] = {
        {0x2758, 0x01}, {0x2713, 0x01}, {0x2719, 0x03}, {0x275a, 0x07}, {0x2760, 0x00}, {0x2761, 0x01}, {0x2704, 0x28},
        {0x2703, 0x03}, {0x2709, 0x1b}, {0x270a, 0x8f}, {0x270b, 0x87}, {0x270c, 0x01}, {0x270d, 0x83}, {0x270e, 0x01},
        {0x270f, 0x80}, {0x2770, 0x11}, {0x273f, 0x22}, {0x2701, 0x00}, {0x2773, 0x3b},
    };

    memset(&s_status, 0, sizeof(s_status));
    memset(&s_in, 0, sizeof(s_in));
    memset(&s_sink, 0, sizeof(s_sink));
    memset(s_seen, 0, sizeof(s_seen));

    gsv_hal_reset(false);
    gsv_hal_sleep_ms(100);
    gsv_hal_reset(true);
    gsv_hal_sleep_ms(100);
    uint8_t probe;
    if (!gsv_hal_read(0x00ff, &probe, 1)) return false;

    put(0x00ff, 0x00);
    put(0x00ff, 0x80);
    put(0x00ff, 0x00);
    gsv_hal_sleep_ms(110);
    for (size_t i = 0; i < COUNT(power_up); i++) put(power_up[i].reg, power_up[i].value);
    const bool memory = memory_pll_start();
    for (size_t i = 0; i < COUNT(equalizer); i++) put(equalizer[i].reg, equalizer[i].value);

    for (size_t i = 0; i < COUNT(s_outputs); i++) output_reset(s_outputs[i]);
    set(0x0001, 0x70, 0);                                   // both outputs take the input
    set(0x0105, 0x3f, 0);
    put(0x0008, 0x11);

    put(0x2640, 0x80);
    put_block(0x2641, (const uint8_t[2]) {0, 0}, 2);
    set(0x2107, 0x01, 0x01);
    set(0x2674, 0x02, 0);                                   // second input stays off
    set(0x0573, 0x02, 0);
    input_hpd(false);
    eq_restart();
    set(0x0090, 0x03, 0x03);
    put(s_capture.link | 0xc4, 0x00);
    set(s_capture.link | 0xc9, 0x0f, 0x0f);
    sink_edid_restart();
    gsv_hal_log("GSV2002 ready%s", memory ? "" : ", memory clock not stable");
    return true;
}

void gsv_poll(void)
{
    s_polls++;
    sink_poll();
    input_poll();
    for (size_t i = 0; i < COUNT(s_outputs); i++) output_poll(s_outputs[i]);
    if (!s_in.stable) return;
    if (s_tv.state != OUT_WAITING && s_in.hdmi) packets_forward();
    audio_poll();
}

const gsv_status_t *gsv_status(void) { return &s_status; }
