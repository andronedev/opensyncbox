//! Encodes colours for the WS2811 strip.
//!
//! A UART at 6.5 Mbaud, 6 data bits, sends one strip bit per byte. The board inverts the line, so the low part of a
//! byte is the high pulse of a bit: 0.92 µs for a one and 0.31 µs for a zero.

/// Bytes needed for one zone.
pub const BYTES_PER_ZONE: usize = 24;

const BIT_ONE: u8 = 0x20;
const BIT_ZERO: u8 = 0x3E;

/// Position of red, green and blue on the wire, as in `BRG` = `[2, 0, 1]`.
pub type Order = [u8; 3];

pub const ORDERS: [Order; 6] = [[0, 1, 2], [0, 2, 1], [1, 0, 2], [1, 2, 0], [2, 0, 1], [2, 1, 0]];

/// Writes the zones to `out` and returns the number of bytes to send.
pub fn encode(rgb: &[u8], order: Order, out: &mut [u8]) -> usize {
    let mut len = 0;
    for (zone, out) in rgb.as_chunks::<3>().0.iter().zip(out.as_chunks_mut::<BYTES_PER_ZONE>().0) {
        for (channel, out) in order.iter().zip(out.as_chunks_mut::<8>().0) {
            let value = zone[*channel as usize];
            for (bit, byte) in out.iter_mut().enumerate() {
                *byte = if value & (0x80 >> bit) != 0 { BIT_ONE } else { BIT_ZERO };
            }
        }
        len += BYTES_PER_ZONE;
    }
    len
}
