//! The whole path from a frame to the bytes of each zone.

use crate::colour::{Decoder, Rgb, Transfer, saturate};
use crate::detect::Detector;
use crate::frame::{Frame, Status};
use crate::layout::{Area, Corner, Layout, Zone};
use crate::letterbox::Letterbox;
use crate::settings::{Setting, Settings};
use crate::strip::{self, Order};
use crate::{MAX_ZONES, ONE};

/// Without a frame for this long, the strip fades out.
const SIGNAL_TIMEOUT_US: u32 = 1_000_000;
/// Average change, in linear light, that counts as a new scene.
const SCENE_CUT: i32 = ONE / 6;
/// Fractions of a level the dithering can show. More would flicker visibly.
const DITHER_STEPS: i32 = 2;

/// A test pattern ends by itself after this long, in case the page that asked for it is gone.
const TEST_TIMEOUT_US: u32 = 5_000_000;

/// A few zones in a plain colour, to find where they are behind the TV.
struct Test {
    first: usize,
    count: usize,
    colour: [u8; 3],
    since: u32,
}

struct Look {
    /// Time to close two thirds of a gap, in microseconds.
    pace: u32,
    /// The same right after a scene change.
    cut_pace: u32,
    /// Light output in percent.
    level: i32,
}

/// Film, game and night.
const LOOKS: [Look; 3] = [
    Look { pace: 160_000, cut_pace: 30_000, level: 100 },
    Look { pace: 20_000, cut_pace: 5_000, level: 100 },
    Look { pace: 450_000, cut_pace: 250_000, level: 20 },
];

pub struct Engine {
    settings: Settings,
    zones: [Option<Zone>; MAX_ZONES],
    decoder: Decoder,
    detector: Detector,
    letterbox: Letterbox,
    status: Option<Status>,
    target: [Rgb; MAX_ZONES],
    current: [Rgb; MAX_ZONES],
    carry: [Rgb; MAX_ZONES],
    output: [u8; MAX_ZONES * 3],
    last_frame: Option<u32>,
    last_tick: Option<u32>,
    cut: bool,
    test: Option<Test>,
}

impl Engine {
    /// Usable in a `static`. [`Self::start`] must run before anything else.
    pub const fn blank() -> Self {
        Self {
            settings: Settings::new(),
            zones: [None; MAX_ZONES],
            decoder: Decoder::blank(),
            detector: Detector::new(),
            letterbox: Letterbox::new(),
            status: None,
            target: [[0; 3]; MAX_ZONES],
            current: [[0; 3]; MAX_ZONES],
            carry: [[0; 3]; MAX_ZONES],
            output: [0; MAX_ZONES * 3],
            last_frame: None,
            last_tick: None,
            cut: false,
            test: None,
        }
    }

    pub fn start(&mut self) {
        self.decoder.load(Transfer::Sdr);
        self.zones = self.layout().zones();
    }

    pub fn get(&self, setting: Setting) -> i32 {
        self.settings.get(setting)
    }

    pub fn set(&mut self, setting: Setting, value: i32) {
        self.settings.set(setting, value);
        if (setting as u8) < Setting::StripZones as u8 {
            self.zones = self.layout().zones();
        }
        if setting == Setting::Hdr {
            self.detector.reset();
        }
    }

    pub fn status(&self) -> Option<Status> {
        self.status
    }

    pub fn transfer(&self) -> Transfer {
        self.decoder.transfer()
    }

    pub fn has_signal(&self) -> bool {
        self.last_frame.is_some()
    }

    pub fn order(&self) -> Order {
        strip::ORDERS[self.get(Setting::ColourOrder) as usize]
    }

    /// R, G and B of every zone, in wiring order.
    pub fn output(&self) -> &[u8] {
        &self.output[..self.get(Setting::StripZones) as usize * 3]
    }

    /// Lights `count` zones from `first` on and nothing else, for a few seconds. No zone ends the test.
    pub fn test(&mut self, first: usize, count: usize, colour: [u8; 3], now: u32) {
        self.test = (count > 0).then_some(Test { first, count, colour, since: now });
    }

    fn layout(&self) -> Layout {
        let zones = |s| self.get(s) as u8;
        Layout {
            left: zones(Setting::Left),
            top: zones(Setting::Top),
            right: zones(Setting::Right),
            bottom: zones(Setting::Bottom),
            start: [Corner::BottomLeft, Corner::TopLeft, Corner::TopRight, Corner::BottomRight]
                [self.get(Setting::StartCorner) as usize],
            clockwise: self.get(Setting::Clockwise) == 1,
            skip: zones(Setting::Skip),
            start_gap: zones(Setting::StartGap),
            end_gap: zones(Setting::EndGap),
        }
    }

    /// Takes a new frame. `now` is a free-running microsecond counter.
    pub fn push(&mut self, frame: &Frame, now: u32) {
        self.status = frame.status.or(self.status);
        // A picture needs a few cells to have edges.
        if frame.width < 4 || frame.height < 4 {
            return;
        }
        self.detector.update(frame);
        let transfer = self.pick_transfer();
        if transfer != self.decoder.transfer() {
            self.decoder.load(transfer);
        }
        let picture = self.letterbox.update(frame, self.get(Setting::Letterbox) == 1);
        let layout = self.layout();
        let depth = self.get(Setting::Depth) as u8;
        let mut change = 0;
        let mut lit = 0;
        for (index, zone) in self.zones.iter().enumerate() {
            let colour = match zone {
                Some(zone) => self.grade(self.average(frame, layout.area(*zone, picture, depth))),
                None => [0; 3],
            };
            if zone.is_some() {
                lit += 1;
                change += (0..3).map(|c| (colour[c] - self.target[index][c]).abs()).max().unwrap_or(0);
            }
            self.target[index] = colour;
        }
        self.cut |= lit > 0 && change / lit > SCENE_CUT;
        self.last_frame = Some(now);
    }

    fn pick_transfer(&self) -> Transfer {
        match self.get(Setting::Hdr) {
            1 => Transfer::Sdr,
            2 => Transfer::Hdr10,
            3 => Transfer::Hlg,
            _ => match self.status.map(|s| s.hdr) {
                Some(status::SDR) => Transfer::Sdr,
                Some(status::HDR10 | status::HDR10_PLUS) => Transfer::Hdr10,
                Some(status::HLG) => Transfer::Hlg,
                _ if self.detector.is_hdr() => Transfer::Hdr10,
                _ => Transfer::Sdr,
            },
        }
    }

    fn average(&self, frame: &Frame, area: Area) -> Rgb {
        let mut sum = [0; 3];
        for y in area.y0..area.y1 {
            let row = &frame.cells[(y * frame.width + area.x0) * 3..(y * frame.width + area.x1) * 3];
            for cell in row.as_chunks::<3>().0 {
                let light = self.decoder.decode(cell);
                (0..3).for_each(|c| sum[c] += light[c]);
            }
        }
        let count = ((area.x1 - area.x0) * (area.y1 - area.y0)) as i32;
        sum.map(|c| c / count)
    }

    fn grade(&self, light: Rgb) -> Rgb {
        let on = self.get(Setting::Enabled);
        let level = on * self.get(Setting::Brightness) * LOOKS[self.get(Setting::Mode) as usize].level / 100;
        let gains = [Setting::Red, Setting::Green, Setting::Blue].map(|s| self.get(s));
        let light = saturate(light, self.get(Setting::Saturation));
        [0, 1, 2].map(|c| light[c] * gains[c] / 100 * level / 100)
    }

    /// Moves the strip towards the picture. Call it at a steady rate, faster than the picture.
    pub fn tick(&mut self, now: u32) {
        let elapsed = self.last_tick.map_or(0, |last| now.wrapping_sub(last)).min(100_000);
        self.last_tick = Some(now);
        if self.last_frame.is_some_and(|last| now.wrapping_sub(last) > SIGNAL_TIMEOUT_US) {
            self.last_frame = None;
            self.target = [[0; 3]; MAX_ZONES];
            self.detector.reset();
        }
        let look = &LOOKS[self.get(Setting::Mode) as usize];
        let extra = self.get(Setting::Smoothing) as u32 * 1000;
        let pace = if self.cut { look.cut_pace } else { look.pace } + extra;
        let share = ((elapsed << 8) / (elapsed + pace).max(1)) as i32;
        let mut widest = 0;
        for index in 0..MAX_ZONES {
            for c in 0..3 {
                let gap = self.target[index][c] - self.current[index][c];
                let step = gap * share / 256;
                // Rounding would otherwise stop the last few units from ever closing.
                self.current[index][c] += if step == 0 { gap.signum() * i32::from(elapsed > 0) } else { step };
                widest = widest.max((self.target[index][c] - self.current[index][c]).abs());
                self.output[index * 3 + c] = dither(self.current[index][c], &mut self.carry[index][c]);
            }
        }
        if widest < SCENE_CUT / 2 {
            self.cut = false;
        }
        self.test = self.test.take().filter(|test| now.wrapping_sub(test.since) < TEST_TIMEOUT_US);
        if let Some(test) = &self.test {
            self.output.fill(0);
            for zone in self.output.as_chunks_mut::<3>().0.iter_mut().skip(test.first).take(test.count) {
                *zone = test.colour;
            }
        }
    }
}

/// HDR codes of the open ESP32 firmware.
mod status {
    pub const SDR: u8 = 0;
    pub const HDR10: u8 = 1;
    pub const HDR10_PLUS: u8 = 2;
    pub const HLG: u8 = 4;
}

/// Shows levels between two steps by alternating them over time.
fn dither(light: i32, carry: &mut i32) -> u8 {
    let wanted = (light * 255 * DITHER_STEPS + ONE / 2) / ONE;
    let total = wanted + *carry;
    let level = (total / DITHER_STEPS).clamp(0, 255);
    *carry = total - level * DITHER_STEPS;
    level as u8
}
