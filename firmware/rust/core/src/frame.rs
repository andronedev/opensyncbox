//! Frames received from the ESP32 over SPI.

/// Bytes before the cells in an open firmware frame.
const HEADER: usize = 16;
/// Length of the status block that follows the cells.
const STATUS: usize = 512;
/// Largest frame of the open ESP32 firmware: 48 x 27 cells plus header and status.
pub const OPEN_LEN: usize = HEADER + 48 * 27 * 3 + STATUS;
/// Frame of the stock ESP32 firmware: 16 x 16 cells and nothing else.
pub const STOCK_LEN: usize = 16 * 16 * 3;

const SENTINEL: [u8; 4] = [0xA5, 0x5A, 0xA5, 0x5A];

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// The buffer has a length no firmware uses.
    Length,
    /// The transfer stopped early or carried something other than a frame.
    Incomplete,
    /// The cells do not match their checksum.
    Checksum,
}

/// HDR mode reported by the HDMI controller, on boards that have one.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Status {
    pub input_present: bool,
    pub hdr: u8,
    pub width: u16,
    pub height: u16,
    pub refresh: u8,
    pub dropouts: u16,
    /// Firmware version times ten.
    pub version: u8,
}

#[derive(Clone, Copy, Debug)]
pub struct Frame<'a> {
    pub width: usize,
    pub height: usize,
    /// Rows from the top, cells from the left, R G B. Empty when the ESP32 has no picture.
    pub cells: &'a [u8],
    pub status: Option<Status>,
    pub stock: bool,
}

/// Marks a buffer before a transfer, so that a short transfer cannot pass for the previous frame.
pub fn prepare(buffer: &mut [u8]) {
    let head = buffer.len().min(HEADER);
    buffer[..head].fill(0);
    if let Some(tail) = buffer.last_chunk_mut::<4>() {
        *tail = SENTINEL;
    }
}

pub fn parse(buffer: &[u8]) -> Result<Frame<'_>, Error> {
    match buffer.len() {
        STOCK_LEN => parse_stock(buffer),
        OPEN_LEN => parse_open(buffer),
        _ => Err(Error::Length),
    }
}

fn parse_stock(buffer: &[u8]) -> Result<Frame<'_>, Error> {
    if buffer.ends_with(&SENTINEL) {
        return Err(Error::Incomplete);
    }
    Ok(Frame { width: 16, height: 16, cells: buffer, status: None, stock: true })
}

fn parse_open(buffer: &[u8]) -> Result<Frame<'_>, Error> {
    let (h, body) = buffer.split_at(HEADER);
    let valid = h.starts_with(b"SBG2")
        && h[6] == !h[4]
        && h[7] == !h[5]
        && h[11] & 1 == 1
        && h[12..] == [0x5A, 0xA5, 0xC3, 0x3C];
    if !valid {
        return Err(Error::Incomplete);
    }
    let (width, height) = (h[4] as usize, h[5] as usize);
    let len = width * height * 3;
    if len + STATUS > body.len() {
        return Err(Error::Length);
    }
    let (cells, rest) = body.split_at(len);
    let sum = cells.iter().fold(0u16, |sum, &c| sum.wrapping_add(c as u16));
    if !cells.is_empty() && sum != u16::from_le_bytes([h[9], h[10]]) {
        return Err(Error::Checksum);
    }
    Ok(Frame { width, height, cells, status: parse_status(&rest[..STATUS]), stock: false })
}

fn parse_status(block: &[u8]) -> Option<Status> {
    let (data, crc) = block.split_at(STATUS - 2);
    if !data.starts_with(b"SBX1") || crc16(data) != u16::from_be_bytes([crc[0], crc[1]]) {
        return None;
    }
    let word = |at: usize| u16::from_le_bytes([data[at], data[at + 1]]);
    Some(Status {
        input_present: data[4] & 0b10 != 0,
        hdr: data[5],
        width: word(6),
        height: word(8),
        refresh: data[10],
        dropouts: word(12),
        version: data[20],
    })
}

/// CRC-16/CCITT with an initial value of 0xFFFF.
pub fn crc16(data: &[u8]) -> u16 {
    data.iter().fold(0xFFFF, |crc, &byte| {
        (0..8).fold(crc ^ ((byte as u16) << 8), |crc, _| if crc & 0x8000 != 0 { (crc << 1) ^ 0x1021 } else { crc << 1 })
    })
}
