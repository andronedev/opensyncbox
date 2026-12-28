#![allow(dead_code)]

use opensyncbox_core::engine::Engine;
use opensyncbox_core::frame::{self, Frame, OPEN_LEN, crc16};

pub const W: usize = 48;
pub const H: usize = 27;

pub fn engine() -> Engine {
    let mut engine = Engine::blank();
    engine.start();
    engine
}

/// An open firmware frame whose cells come from `paint(x, y)`. `hdr` is the mode reported by the HDMI controller.
pub fn wire(paint: impl Fn(usize, usize) -> [u8; 3], hdr: u8) -> Vec<u8> {
    let cells: Vec<u8> = (0..W * H).flat_map(|i| paint(i % W, i / W)).collect();
    let sum = cells.iter().fold(0u16, |s, &c| s.wrapping_add(c as u16)).to_le_bytes();
    let mut out = b"SBG2".to_vec();
    out.extend([W as u8, H as u8, !W as u8, !H as u8, 7, sum[0], sum[1], 1, 0x5A, 0xA5, 0xC3, 0x3C]);
    out.extend(cells);
    let mut status = vec![0; 510];
    status[..6].copy_from_slice(&[b'S', b'B', b'X', b'1', 0b11, hdr]);
    status[6..11].copy_from_slice(&[0x00, 0x0F, 0x70, 0x08, 60]);
    status[20] = 147;
    let crc = crc16(&status).to_be_bytes();
    out.extend(status);
    out.extend(crc);
    assert_eq!(out.len(), OPEN_LEN);
    out
}

pub fn parse(wire: &[u8]) -> Frame<'_> {
    frame::parse(wire).unwrap()
}

/// Feeds the same frame for a while, at 60 pictures and 120 strip updates per second.
pub fn run(engine: &mut Engine, wire: &[u8], frames: u32, now: &mut u32) {
    for _ in 0..frames {
        engine.push(&parse(wire), *now);
        for _ in 0..2 {
            *now = now.wrapping_add(8_333);
            engine.tick(*now);
        }
    }
}

pub fn zone(engine: &Engine, index: usize) -> [u8; 3] {
    engine.output()[index * 3..][..3].try_into().unwrap()
}
