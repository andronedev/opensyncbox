use opensyncbox_core::{sacn, strip};

#[test]
fn encodes_one_byte_per_bit_in_strip_order() {
    let mut out = [0; 48];
    let brg = strip::ORDERS[4];
    assert_eq!(brg, [2, 0, 1]);
    assert_eq!(strip::encode(&[0x80, 0x01, 0xFF, 0, 0, 0], brg, &mut out), 48);
    assert_eq!(out[..8], [0x20; 8], "blue first");
    assert_eq!(out[8..16], [0x20, 0x3E, 0x3E, 0x3E, 0x3E, 0x3E, 0x3E, 0x3E], "then red");
    assert_eq!(out[16..24], [0x3E, 0x3E, 0x3E, 0x3E, 0x3E, 0x3E, 0x3E, 0x20], "then green");
    assert_eq!(out[24..], [0x3E; 24]);
}

#[test]
fn a_short_buffer_never_overflows() {
    assert_eq!(strip::encode(&[1; 9], strip::ORDERS[0], &mut [0; 30]), 24);
}

#[test]
fn builds_a_valid_sacn_packet() {
    let mut out = [0; sacn::MAX_LEN];
    let len = sacn::packet(&mut out, [9; 16], 0x0102, 3, &[1, 2, 3]).unwrap();
    assert_eq!(len, 129);
    assert_eq!(&out[4..13], b"ASC-E1.17");
    assert_eq!(out[16..18], [0x70, 113]);
    assert_eq!(out[38..40], [0x70, 91]);
    assert_eq!(out[115..117], [0x70, 14]);
    assert_eq!(out[113..115], [1, 2]);
    assert_eq!(out[123..125], [0, 4]);
    assert_eq!(out[125..129], [0, 1, 2, 3]);
    assert!(sacn::packet(&mut out, [0; 16], 1, 0, &[0; 513]).is_none());
}
