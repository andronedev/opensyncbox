//! Reads DDP packets, which carry colours over UDP (http://www.3waylabs.com/ddp).
//!
//! Anyone on the network can send one, so nothing in it is trusted.

use crate::MAX_ZONES;

pub const PORT: u16 = 4048;
const HEADER: usize = 10;
const TIMECODE: usize = 4;
const ROOM: usize = MAX_ZONES * 3;
/// Longest packet with colours for this strip.
pub const MAX_LEN: usize = HEADER + TIMECODE + ROOM;

const VERSION_MASK: u8 = 0xC0;
const VERSION_1: u8 = 0x40;
const HAS_TIMECODE: u8 = 0x10;
/// Storage, reply and query: everything that is not colours to show now.
const NOT_COLOURS: u8 = 0x0E;
/// RGB with 8 bits: undefined, the value many senders use, and the one of the specification.
const RGB_TYPES: [u8; 3] = [0x00, 0x01, 0x0B];
/// The default output, and every device.
const DESTINATIONS: [u8; 2] = [1, 255];

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// The packet is not exactly as long as it says, or holds no colour.
    Length,
    /// Another version, a question, or colours in another format.
    Unsupported,
    /// The colours start or stop in the middle of a zone.
    Misaligned,
    /// The colours go past the longest strip.
    OutOfRange,
}

/// Whole zones that fit in the longest strip.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Packet<'a> {
    /// Position of the first colour, in bytes.
    pub offset: usize,
    /// R, G and B of each zone, in wiring order.
    pub rgb: &'a [u8],
}

pub fn parse(data: &[u8]) -> Result<Packet<'_>, Error> {
    let (header, rest) = data.split_first_chunk::<HEADER>().ok_or(Error::Length)?;
    let [flags, _sequence, kind, destination, o0, o1, o2, o3, l0, l1] = *header;
    if flags & VERSION_MASK != VERSION_1
        || flags & NOT_COLOURS != 0
        || !RGB_TYPES.contains(&kind)
        || !DESTINATIONS.contains(&destination)
    {
        return Err(Error::Unsupported);
    }
    let rgb = if flags & HAS_TIMECODE == 0 { rest } else { rest.get(TIMECODE..).ok_or(Error::Length)? };
    if rgb.is_empty() || rgb.len() != u16::from_be_bytes([l0, l1]) as usize {
        return Err(Error::Length);
    }
    let offset = u32::from_be_bytes([o0, o1, o2, o3]) as usize;
    if !offset.is_multiple_of(3) || !rgb.len().is_multiple_of(3) {
        return Err(Error::Misaligned);
    }
    if offset > ROOM || rgb.len() > ROOM - offset {
        return Err(Error::OutOfRange);
    }
    Ok(Packet { offset, rgb })
}
