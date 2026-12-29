//! Tells when the picture stops moving, as it does during a pause.
//!
//! The picture arrives through an analogue conversion, so two frames of the same image differ by a few levels.

use crate::frame::Frame;

const CELLS: usize = 48 * 27;
/// Change of a cell, in levels of 255, that noise can explain.
const NOISE: u8 = 3;
/// Cells that must change together.
const MOVED_CELLS: usize = 3;
/// Frames in a row that must differ, so that a single bad one changes nothing.
const MOVED_FRAMES: u8 = 2;
const STILL_AFTER_US: u32 = 1_500_000;
/// The remembered picture follows the real one by one level this often. The converters drift with their temperature,
/// which must not look like movement in the middle of a long pause.
const FOLLOW_EVERY_US: u32 = 2_000_000;

pub struct Still {
    size: (usize, usize),
    /// Brightness of each cell when the picture last moved.
    seen: [u8; CELLS],
    moved_frames: u8,
    since: u32,
    followed: u32,
    still: bool,
}

impl Still {
    pub const fn new() -> Self {
        Self { size: (0, 0), seen: [0; CELLS], moved_frames: 0, since: 0, followed: 0, still: false }
    }

    pub fn is_still(&self) -> bool {
        self.still
    }

    pub fn reset(&mut self) {
        self.size = (0, 0);
        self.still = false;
    }

    pub fn update(&mut self, frame: &Frame, now: u32) {
        let size = (frame.width, frame.height);
        if size != self.size {
            self.size = size;
            self.moved(frame, now);
            return;
        }
        // The stock firmware sends a meaningless last column.
        let columns = frame.width - usize::from(frame.stock);
        let changed = brightness(frame)
            .zip(&self.seen)
            .enumerate()
            .filter(|(index, (new, old))| new.abs_diff(**old) > NOISE && index % frame.width < columns)
            .count();
        if changed >= MOVED_CELLS {
            self.moved_frames += 1;
            if self.moved_frames >= MOVED_FRAMES {
                self.moved(frame, now);
            }
            return;
        }
        self.moved_frames = 0;
        self.still |= now.wrapping_sub(self.since) >= STILL_AFTER_US;
        if now.wrapping_sub(self.followed) >= FOLLOW_EVERY_US {
            self.followed = now;
            for (new, old) in brightness(frame).zip(&mut self.seen) {
                *old = old.saturating_add_signed((new as i16 - *old as i16).signum() as i8);
            }
        }
    }

    fn moved(&mut self, frame: &Frame, now: u32) {
        for (new, old) in brightness(frame).zip(&mut self.seen) {
            *old = new;
        }
        self.moved_frames = 0;
        self.since = now;
        self.followed = now;
        self.still = false;
    }
}

fn brightness(frame: &Frame) -> impl Iterator<Item = u8> {
    frame.cells.as_chunks::<3>().0.iter().map(|&[r, g, b]| ((r as u16 + 2 * g as u16 + b as u16) / 4) as u8)
}
