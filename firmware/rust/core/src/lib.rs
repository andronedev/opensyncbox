//! Turns the small picture sent by the ESP32 into strip colours.
//!
//! No hardware access, no heap, integer maths on the per-frame path. The same code runs in the box and in the
//! simulator.
#![no_std]
#![forbid(unsafe_code)]

pub mod ambient;
pub mod colour;
pub mod ddp;
pub mod detect;
pub mod engine;
pub mod frame;
pub mod layout;
pub mod letterbox;
pub mod sacn;
pub mod settings;
pub mod still;
pub mod strip;

/// Largest number of independently driven zones.
pub const MAX_ZONES: usize = 64;

/// Full light output in the linear fixed-point scale used everywhere.
pub const ONE: i32 = 1 << 14;
