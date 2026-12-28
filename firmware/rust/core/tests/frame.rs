mod common;

use common::{H, W, wire};
use opensyncbox_core::frame::{Error, OPEN_LEN, STOCK_LEN, parse, prepare};

fn picture() -> Vec<u8> {
    wire(|x, y| [x as u8, y as u8, 200], 1)
}

#[test]
fn reads_a_whole_frame() {
    let wire = picture();
    let frame = parse(&wire).unwrap();
    assert_eq!((frame.width, frame.height), (W, H));
    assert_eq!(&frame.cells[(2 * W + 5) * 3..][..3], [5, 2, 200]);
    let status = frame.status.unwrap();
    assert_eq!((status.width, status.height, status.refresh), (3840, 2160, 60));
    assert!(status.input_present);
}

#[test]
fn refuses_a_damaged_picture() {
    let mut wire = picture();
    wire[500] ^= 0x10;
    assert_eq!(parse(&wire).unwrap_err(), Error::Checksum);
}

#[test]
fn refuses_a_damaged_header() {
    for at in [0, 4, 6, 12] {
        let mut wire = picture();
        wire[at] ^= 1;
        assert_eq!(parse(&wire).unwrap_err(), Error::Incomplete, "byte {at}");
    }
}

#[test]
fn refuses_dimensions_larger_than_the_frame() {
    let mut wire = picture();
    (wire[4], wire[6]) = (255, 0);
    assert_eq!(parse(&wire).unwrap_err(), Error::Length);
}

#[test]
fn ignores_a_damaged_status() {
    let mut wire = picture();
    wire[OPEN_LEN - 100] ^= 1;
    assert!(parse(&wire).unwrap().status.is_none());
}

#[test]
fn accepts_a_frame_without_picture() {
    let mut wire = picture();
    wire.copy_within(16 + W * H * 3.., 16);
    wire[4..8].copy_from_slice(&[0, 0, 255, 255]);
    let frame = parse(&wire).unwrap();
    assert!(frame.cells.is_empty());
    assert!(frame.status.is_some());
}

#[test]
fn a_transfer_that_never_happened_is_not_a_frame() {
    let mut open = picture();
    prepare(&mut open);
    assert_eq!(parse(&open).unwrap_err(), Error::Incomplete);
    let mut stock = vec![90; STOCK_LEN];
    assert!(parse(&stock).unwrap().stock);
    prepare(&mut stock);
    assert_eq!(parse(&stock).unwrap_err(), Error::Incomplete);
}

#[test]
fn any_bytes_are_safe() {
    let mut seed = 1u32;
    for _ in 0..2_000 {
        let mut wire = picture();
        for _ in 0..4 {
            seed = seed.wrapping_mul(1_664_525).wrapping_add(1_013_904_223);
            let at = if seed & 1 == 0 { seed as usize / 2 % 20 } else { seed as usize / 2 % OPEN_LEN };
            wire[at] = (seed >> 24) as u8;
        }
        let _ = parse(&wire);
    }
    assert_eq!(parse(&[]).unwrap_err(), Error::Length);
}
