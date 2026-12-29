use opensyncbox_core::ddp::{Error, MAX_LEN, parse};

/// A packet that claims `offset` and `len`, whatever it holds.
fn packet(offset: u32, len: u16, rgb: &[u8]) -> Vec<u8> {
    let mut data = vec![0x41, 1, 0x0B, 1];
    data.extend(offset.to_be_bytes());
    data.extend(len.to_be_bytes());
    data.extend(rgb);
    data
}

fn with(at: usize, value: u8) -> Vec<u8> {
    let mut data = packet(0, 3, &[1, 2, 3]);
    data[at] = value;
    data
}

#[test]
fn reads_whole_zones() {
    let data = packet(6, 6, &[1, 2, 3, 4, 5, 6]);
    let packet = parse(&data).unwrap();
    assert_eq!((packet.offset, packet.rgb), (6, &[1, 2, 3, 4, 5, 6][..]));
}

#[test]
fn accepts_what_common_senders_use() {
    // No push, no sequence number, the usual types, every device.
    for data in [with(0, 0x40), with(1, 0), with(2, 0), with(2, 1), with(3, 255)] {
        assert_eq!(parse(&data).unwrap().rgb, [1, 2, 3], "{data:?}");
    }
}

#[test]
fn skips_the_timecode() {
    let mut data = packet(0, 3, &[9, 9, 9, 9, 1, 2, 3]);
    data[0] = 0x51;
    assert_eq!(parse(&data).unwrap().rgb, [1, 2, 3]);
    for len in 10..data.len() {
        assert_eq!(parse(&data[..len]), Err(Error::Length));
    }
}

#[test]
fn refuses_short_packets() {
    let data = packet(0, 6, &[1; 6]);
    for len in 0..data.len() {
        assert_eq!(parse(&data[..len]), Err(Error::Length), "{len} bytes");
    }
    assert_eq!(parse(&packet(0, 0, &[])), Err(Error::Length));
}

#[test]
fn refuses_a_length_that_is_not_the_real_one() {
    for claimed in [0, 3, 9, 192, u16::MAX] {
        assert_eq!(parse(&packet(0, claimed, &[1; 6])), Err(Error::Length), "{claimed}");
    }
}

#[test]
fn refuses_oversized_packets() {
    let full = packet(0, 192, &[1; 192]);
    assert!(full.len() <= MAX_LEN && parse(&full).is_ok());
    assert_eq!(parse(&packet(0, 195, &[1; 195])), Err(Error::OutOfRange));
    assert_eq!(parse(&packet(0, 1440, &[1; 1440])), Err(Error::OutOfRange));
}

#[test]
fn refuses_colours_past_the_strip() {
    assert!(parse(&packet(189, 3, &[1; 3])).is_ok());
    for offset in [192, 195, 0x7FFF_FFFE, 0xFFFF_FFFF, 0xFFFF_FFFC] {
        assert_eq!(parse(&packet(offset, 3, &[1; 3])), Err(Error::OutOfRange), "{offset}");
    }
    assert_eq!(parse(&packet(189, 6, &[1; 6])), Err(Error::OutOfRange));
}

#[test]
fn refuses_colours_that_split_a_zone() {
    for offset in [1, 2, 4, 191] {
        assert_eq!(parse(&packet(offset, 3, &[1; 3])), Err(Error::Misaligned), "{offset}");
    }
    assert_eq!(parse(&packet(0, 4, &[1; 4])), Err(Error::Misaligned));
}

#[test]
fn refuses_everything_that_is_not_colours() {
    // Versions 0, 2 and 3, storage, reply, query, RGBW, 16 bits, and the other destinations.
    for data in [
        with(0, 0x01),
        with(0, 0x81),
        with(0, 0xC1),
        with(0, 0x49),
        with(0, 0x45),
        with(0, 0x43),
        with(2, 0x1B),
        with(2, 0x0C),
        with(3, 0),
        with(3, 250),
        with(3, 251),
    ] {
        assert_eq!(parse(&data), Err(Error::Unsupported), "{data:?}");
    }
}

#[test]
fn survives_random_bytes() {
    let mut state = 1u32;
    let mut random = || {
        state = state.wrapping_mul(1_664_525).wrapping_add(1_013_904_223);
        (state >> 24) as u8
    };
    for _ in 0..200_000 {
        let mut data: Vec<u8> = (0..random() as usize % 230).map(|_| random()).collect();
        // Past the first checks, or almost nothing would get further.
        for (byte, value) in data.iter_mut().zip([0x41, 1, 1, 1, 0, 0, 0]) {
            if random() > 20 {
                *byte = value;
            }
        }
        if let Ok(packet) = parse(&data) {
            assert!(packet.offset + packet.rgb.len() <= 192);
        }
    }
}
