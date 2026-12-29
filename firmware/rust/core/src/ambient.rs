//! Two edge colours and the brightness of the picture, for screens beside the TV that extend it with a slow glow.

use crate::colour::{Rgb, screen_code, screen_level};

/// Ten measures per second are plenty for a slow glow, and leave the time to the strip.
const MEASURE_EVERY_US: u32 = 100_000;
/// Time to close two thirds of a gap.
const PACE_US: u32 = 700_000;
const REPORT_EVERY_US: u32 = 2_000_000;
/// Change of a colour that can be seen, in levels of 255 on a screen.
const COLOUR_STEP: u8 = 5;
/// Below this brightness, in thousandths, small changes are told too: that is where the screens go out.
const DARK: u16 = 150;
const DARK_STEP: u16 = 5;
const BRIGHT_STEP: u16 = 20;

/// What to tell, and which parts of it are new.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Report {
    /// Lower half of the left edge, as a screen shows it.
    pub left: Option<[u8; 3]>,
    /// Upper half of the right edge.
    pub right: Option<[u8; 3]>,
    /// Mean luminance of the whole picture as a screen shows it, in thousandths.
    pub brightness: Option<u16>,
}

pub struct Ambient {
    /// Left, right, then the brightness on its own.
    light: [i32; 7],
    measured: Option<u32>,
    reported: Option<u32>,
    left: [u8; 3],
    right: [u8; 3],
    brightness: u16,
}

impl Ambient {
    pub const fn new() -> Self {
        Self { light: [0; 7], measured: None, reported: None, left: [0; 3], right: [0; 3], brightness: 0 }
    }

    pub fn is_due(&self, now: u32) -> bool {
        self.measured.is_none_or(|last| now.wrapping_sub(last) >= MEASURE_EVERY_US)
    }

    pub fn update(&mut self, [r0, g0, b0]: Rgb, [r1, g1, b1]: Rgb, brightness: i32, now: u32) {
        let elapsed = self.measured.map_or(MEASURE_EVERY_US, |last| now.wrapping_sub(last)).min(PACE_US);
        self.measured = Some(now);
        let share = ((elapsed * 256) / (elapsed + PACE_US)) as i32;
        for (light, goal) in self.light.iter_mut().zip([r0, g0, b0, r1, g1, b1, brightness]) {
            let gap = goal - *light;
            let step = gap * share / 256;
            // Rounding would otherwise keep a black picture slightly lit.
            *light += if step == 0 { gap.signum() } else { step };
        }
    }

    /// Without a picture, everything is black.
    pub fn clear(&mut self) {
        self.light = [0; 7];
        self.measured = None;
    }

    /// What changed visibly since the last report, at most once every two seconds.
    pub fn report(&mut self, now: u32) -> Option<Report> {
        if self.reported.is_some_and(|last| now.wrapping_sub(last) < REPORT_EVERY_US) {
            return None;
        }
        let first = self.reported.is_none();
        let [r0, g0, b0, r1, g1, b1, brightness] = self.light;
        let left = [r0, g0, b0].map(screen_code);
        let right = [r1, g1, b1].map(screen_code);
        let brightness = (screen_level(brightness) * 1000.0 + 0.5) as u16;
        let report = Report {
            left: (first || colour_changed(self.left, left)).then_some(left),
            right: (first || colour_changed(self.right, right)).then_some(right),
            brightness: (first || brightness_changed(self.brightness, brightness)).then_some(brightness),
        };
        if report == Report::default() {
            return None;
        }
        self.reported = Some(now);
        self.left = report.left.unwrap_or(self.left);
        self.right = report.right.unwrap_or(self.right);
        self.brightness = report.brightness.unwrap_or(self.brightness);
        Some(report)
    }
}

/// Black is always told, however close the last colour was.
fn colour_changed(old: [u8; 3], new: [u8; 3]) -> bool {
    old != new && (new == [0; 3] || (0..3).any(|c| old[c].abs_diff(new[c]) >= COLOUR_STEP))
}

fn brightness_changed(old: u16, new: u16) -> bool {
    let step = if old.min(new) < DARK { DARK_STEP } else { BRIGHT_STEP };
    old != new && (new == 0 || old.abs_diff(new) >= step)
}
