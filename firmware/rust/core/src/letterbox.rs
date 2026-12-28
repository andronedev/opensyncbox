//! Finds black bars, so that a wide film still lights every side.

use crate::frame::Frame;
use crate::layout::Area;

/// Codes up to this value count as black.
const BLACK: u8 = 12;
/// Frames before a smaller picture is believed: dark scenes must not look like bars.
const SHRINK_AFTER: u16 = 90;
/// Frames before a larger picture is believed.
const GROW_AFTER: u16 = 3;

#[derive(Clone, Copy)]
pub struct Letterbox {
    size: (usize, usize),
    bars: (usize, usize),
    candidate: (usize, usize),
    seen: u16,
}

impl Letterbox {
    pub const fn new() -> Self {
        Self { size: (0, 0), bars: (0, 0), candidate: (0, 0), seen: 0 }
    }

    /// Bars are symmetrical, so one width and one height describe them.
    pub fn update(&mut self, frame: &Frame, enabled: bool) -> Area {
        let (w, h) = (frame.width, frame.height);
        if self.size != (w, h) || !enabled {
            *self = Self { size: (w, h), ..Self::new() };
        }
        if enabled && let Some(found) = measure(frame) {
            if found != self.candidate {
                self.candidate = found;
                self.seen = 0;
            }
            self.seen = self.seen.saturating_add(1);
            let grows = found.0 < self.bars.0 || found.1 < self.bars.1;
            if self.seen >= if grows { GROW_AFTER } else { SHRINK_AFTER } {
                self.bars = found;
            }
        }
        // The stock firmware sends a dim first column and a meaningless last one.
        let edge = usize::from(frame.stock);
        // The first cell next to a bar is a mix of bar and picture.
        let inside = |bar: usize| if bar == 0 { 0 } else { bar + 1 };
        let (x, y) = (inside(self.bars.0) + edge, inside(self.bars.1));
        Area { x0: x, x1: w - x, y0: y, y1: h - y }
    }
}

/// Width of the side bars and height of the top and bottom bars. `None` when the whole picture is dark.
fn measure(frame: &Frame) -> Option<(usize, usize)> {
    let (w, h) = (frame.width, frame.height);
    let edge = usize::from(frame.stock);
    let lit = |x: usize, y: usize| frame.cells[(y * w + x) * 3..][..3].iter().any(|&c| c > BLACK);
    let row = |y: usize| (edge..w - edge).any(|x| lit(x, y));
    let column = |x: usize| (0..h).any(|y| lit(x, y));
    let top = (0..h).position(row)?;
    let bottom = (0..h).rev().position(row)?;
    let left = (edge..w - edge).position(column)?;
    let right = (edge..w - edge).rev().position(column)?;
    let bar = |a: usize, b: usize, size: usize| {
        let bar = a.min(b);
        if a.abs_diff(b) <= 1 && bar <= size / 4 { bar } else { 0 }
    };
    Some((bar(left, right, w), bar(top, bottom, h)))
}
