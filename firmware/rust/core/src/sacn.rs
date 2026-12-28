//! Builds E1.31 (sACN) packets, understood by WLED and most network lights.

pub const PORT: u16 = 5568;
const HEADER: usize = 126;
pub const MAX_LEN: usize = HEADER + 512;

/// Writes one data packet and returns its length, or `None` if it does not fit.
pub fn packet(out: &mut [u8], id: [u8; 16], universe: u16, sequence: u8, rgb: &[u8]) -> Option<usize> {
    let len = HEADER + rgb.len();
    if rgb.len() > 512 || out.len() < len {
        return None;
    }
    let out = &mut out[..len];
    out.fill(0);
    let mut put = |at: usize, bytes: &[u8]| out[at..at + bytes.len()].copy_from_slice(bytes);
    let section = |start: usize| (0x7000 | (len - start) as u16).to_be_bytes();
    put(0, &[0x00, 0x10]);
    put(4, b"ASC-E1.17");
    put(16, &section(16));
    put(21, &[0x04]);
    put(22, &id);
    put(38, &section(38));
    put(43, &[0x02]);
    put(44, b"OpenSyncBox");
    put(108, &[100]);
    put(111, &[sequence]);
    put(113, &universe.to_be_bytes());
    put(115, &section(115));
    put(117, &[0x02, 0xA1]);
    put(122, &[0x01]);
    put(123, &(rgb.len() as u16 + 1).to_be_bytes());
    put(HEADER, rgb);
    Some(len)
}
