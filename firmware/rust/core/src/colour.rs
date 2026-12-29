//! From picture codes to linear light.

use crate::ONE;

pub type Rgb = [i32; 3];

/// Luminance of ordinary white in an HDR picture, in cd/m² (ITU-R BT.2408).
const HDR_WHITE: f32 = 203.0;
/// Highlights above this many times white all look the same on the strip.
const HDR_CEILING: f32 = 9.0;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Transfer {
    Sdr,
    Hdr10,
    Hlg,
}

/// Lookup table from an 8-bit code to linear light.
pub struct Decoder {
    transfer: Transfer,
    table: [i32; 256],
}

impl Decoder {
    pub fn new(transfer: Transfer) -> Self {
        let mut decoder = Self::blank();
        decoder.load(transfer);
        decoder
    }

    /// A decoder that turns everything black until [`Self::load`] is called.
    pub const fn blank() -> Self {
        Self { transfer: Transfer::Sdr, table: [0; 256] }
    }

    /// Computes the table in place, which spares the small stacks of the chip.
    pub fn load(&mut self, transfer: Transfer) {
        self.transfer = transfer;
        for (code, out) in self.table.iter_mut().enumerate() {
            let v = code as f32 / 255.0;
            let light = match transfer {
                Transfer::Sdr => sdr(v),
                Transfer::Hdr10 => pq(v) / HDR_WHITE,
                Transfer::Hlg => hlg(v) / HDR_WHITE,
            };
            *out = (light.min(HDR_CEILING) * ONE as f32 + 0.5) as i32;
        }
    }

    pub fn transfer(&self) -> Transfer {
        self.transfer
    }

    /// Linear BT.709 light of one cell, with every channel in `0..=ONE`.
    pub fn decode(&self, cell: &[u8]) -> Rgb {
        let rgb = [0, 1, 2].map(|c| self.table[cell[c] as usize]);
        if self.transfer == Transfer::Sdr { rgb } else { fit(bt2020_to_bt709(rgb)) }
    }

    /// Luminance of one cell in `0..=ONE`, for less work than [`Self::decode`].
    pub fn luminance(&self, cell: &[u8]) -> i32 {
        let rgb = [0, 1, 2].map(|c| self.table[cell[c] as usize]);
        if self.transfer == Transfer::Sdr { luminance(rgb) } else { luminance_bt2020(rgb).min(ONE) }
    }
}

/// Light of an ordinary screen. Input and output go from 0 to 1.
pub fn sdr(v: f32) -> f32 {
    libm::powf(v, 2.2)
}

/// The code that gives this light on an ordinary screen.
pub fn screen_code(light: i32) -> u8 {
    (screen_level(light) * 255.0 + 0.5) as u8
}

/// Light as the eye judges it, from 0 to 1: a dark scene gives a few per cent and not almost nothing.
pub fn screen_level(light: i32) -> f32 {
    libm::powf(light as f32 / ONE as f32, 1.0 / 2.2)
}

/// SMPTE ST 2084, in cd/m².
fn pq(v: f32) -> f32 {
    let p = libm::powf(v, 1.0 / 78.84375);
    let n = (p - 0.8359375).max(0.0) / (18.851_563 - 18.6875 * p);
    10_000.0 * libm::powf(n, 1.0 / 0.159_301_76)
}

/// ITU-R BT.2100 HLG on a 1000 cd/m² display, with the system gamma applied per channel.
fn hlg(v: f32) -> f32 {
    let scene =
        if v <= 0.5 { v * v / 3.0 } else { (libm::expf((v - 0.559_910_7) / 0.178_832_77) + 0.284_668_92) / 12.0 };
    1000.0 * libm::powf(scene, 1.2)
}

fn bt2020_to_bt709([r, g, b]: Rgb) -> Rgb {
    [(6801 * r - 2407 * g - 298 * b) >> 12, (-510 * r + 4640 * g - 34 * b) >> 12, (-75 * r - 412 * g + 4583 * b) >> 12]
        .map(|c| c.max(0))
}

/// Dims a colour that is too bright as a whole, so that its hue stays.
pub fn fit(rgb: Rgb) -> Rgb {
    let peak = rgb[0].max(rgb[1]).max(rgb[2]);
    if peak <= ONE { rgb } else { rgb.map(|c| ((c as i64 * ONE as i64) / peak as i64) as i32) }
}

pub fn luminance([r, g, b]: Rgb) -> i32 {
    (54 * r + 183 * g + 19 * b) >> 8
}

fn luminance_bt2020([r, g, b]: Rgb) -> i32 {
    (67 * r + 174 * g + 15 * b) >> 8
}

/// `amount` is in percent: 0 gives grey, 100 changes nothing.
pub fn saturate(rgb: Rgb, amount: i32) -> Rgb {
    let grey = luminance(rgb);
    fit(rgb.map(|c| (grey + (c - grey) * amount / 100).max(0)))
}
