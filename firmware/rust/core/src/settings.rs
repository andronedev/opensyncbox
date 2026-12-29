//! Everything a user can change, as plain integers.

use crate::MAX_ZONES;

macro_rules! settings {
    ($($(#[$doc:meta])* $name:ident = $id:literal, $min:literal..=$max:literal, $default:literal;)*) => {
        #[derive(Clone, Copy, Debug, PartialEq, Eq)]
        #[repr(u8)]
        pub enum Setting { $($(#[$doc])* $name = $id,)* }

        impl Setting {
            pub const ALL: &[Self] = &[$(Self::$name),*];

            pub fn from_id(id: u8) -> Option<Self> {
                match id { $($id => Some(Self::$name),)* _ => None }
            }

            /// Lowest, highest and default values.
            pub const fn range(self) -> (i32, i32, i32) {
                match self { $(Self::$name => ($min, $max, $default),)* }
            }
        }
    };
}

settings! {
    /// Zones on the left side, seen from the front.
    Left = 0, 0..=32, 6;
    Top = 1, 0..=32, 12;
    Right = 2, 0..=32, 6;
    Bottom = 3, 0..=32, 0;
    /// 0 bottom left, 1 top left, 2 top right, 3 bottom right.
    StartCorner = 4, 0..=3, 3;
    Clockwise = 5, 0..=1, 0;
    /// Dark zones before the first lit one.
    Skip = 6, 0..=32, 0;
    /// Zones on the whole strip.
    StripZones = 7, 1..=64, 28;
    /// Index in [`crate::strip::ORDERS`].
    ColourOrder = 8, 0..=5, 4;
    /// 0 film, 1 game, 2 night.
    Mode = 9, 0..=2, 0;
    /// 0 automatic, 1 SDR, 2 HDR10, 3 HLG.
    Hdr = 10, 0..=3, 0;
    /// Of the picture and of the plain colour. Dark is what [`Self::Enabled`] is for.
    Brightness = 11, 1..=100, 100;
    Saturation = 12, 0..=200, 120;
    /// Share of the picture that colours a zone, in percent.
    Depth = 13, 1..=40, 10;
    /// Gains against a tinted wall or a tinted strip, in percent.
    Red = 14, 0..=100, 100;
    Green = 15, 0..=100, 100;
    Blue = 16, 0..=100, 100;
    Letterbox = 17, 0..=1, 1;
    /// Extra smoothing on top of the mode, in milliseconds.
    Smoothing = 18, 0..=1000, 0;
    /// 0 fades the strip out and keeps it dark.
    Enabled = 19, 0..=1, 1;
    /// Bare part of the first side, between the corner and the strip, in percent of that side.
    StartGap = 20, 0..=90, 0;
    /// The same on the last side, after the end of the strip.
    EndGap = 21, 0..=90, 0;
    /// What the strip shows while it is enabled: 0 the picture, 1 a plain colour.
    Source = 22, 0..=1, 0;
    /// The plain colour, as 0xRRGGBB on a screen.
    Colour = 23, 0..=0xFF_FFFF, 0xFF_AA5A;
}

pub struct Settings([i32; Setting::ALL.len()]);

impl Settings {
    /// Every setting at its default value.
    pub const fn new() -> Self {
        let mut values = [0; Setting::ALL.len()];
        let mut i = 0;
        while i < values.len() {
            values[Setting::ALL[i] as usize] = Setting::ALL[i].range().2;
            i += 1;
        }
        Self(values)
    }

    pub fn get(&self, setting: Setting) -> i32 {
        self.0[setting as usize]
    }

    /// Stores the value, brought back into range.
    pub fn set(&mut self, setting: Setting, value: i32) {
        let (min, max, _) = setting.range();
        self.0[setting as usize] = value.clamp(min, max);
    }
}

const _: () = assert!(Setting::StripZones.range().1 as usize == MAX_ZONES);
