//! Guesses whether a picture is HDR10, for boards whose HDMI controller does not say so.
//!
//! In a PQ picture ordinary white sits near code 148, codes above 215 are rare, and the wide BT.2020 primaries keep
//! every channel of a colour well above zero. Ordinary video regularly breaks both rules. This is a guess: a dull
//! ordinary film can pass for HDR, which is why the mode can also be set by hand.

use crate::frame::Frame;

/// Bright frames without any sign of ordinary video before HDR is assumed: about 15 s at 60 frames per second.
const PATIENCE: u16 = 900;
/// Frames with such a sign before ordinary video is assumed.
const DOUBT: u8 = 12;

pub struct Detector {
    hdr: bool,
    calm: u16,
    signs: u8,
}

impl Detector {
    pub const fn new() -> Self {
        Self { hdr: false, calm: 0, signs: 0 }
    }

    pub fn is_hdr(&self) -> bool {
        self.hdr
    }

    pub fn reset(&mut self) {
        *self = Self::new();
    }

    pub fn update(&mut self, frame: &Frame) {
        let (mut bright, mut ordinary) = (0usize, 0usize);
        for cell in frame.cells.as_chunks::<3>().0 {
            let peak = cell[0].max(cell[1]).max(cell[2]);
            let low = cell[0].min(cell[1]).min(cell[2]);
            let middle = (cell[0] as u16 + cell[1] as u16 + cell[2] as u16 - peak as u16 - low as u16) as u8;
            bright += usize::from(peak >= 110);
            ordinary += usize::from(peak > 215 || (peak >= 100 && middle < peak / 4));
        }
        let cells = frame.width * frame.height;
        if ordinary * 100 >= cells {
            self.calm = 0;
            self.signs = self.signs.saturating_add(1);
            if self.signs >= DOUBT {
                self.hdr = false;
            }
        } else if bright * 20 >= cells {
            self.signs = self.signs.saturating_sub(1);
            self.calm = self.calm.saturating_add(1);
            if self.calm >= PATIENCE {
                self.hdr = true;
            }
        }
    }
}
