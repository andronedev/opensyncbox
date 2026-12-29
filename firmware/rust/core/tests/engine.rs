mod common;

use common::{H, W, engine, parse, run, wire, zone};
use opensyncbox_core::colour::Transfer;
use opensyncbox_core::settings::Setting;

const SDR: u8 = 0;
const HDR10: u8 = 1;
const HLG: u8 = 4;
const UNKNOWN: u8 = 255;

/// Left red, top green, right blue.
fn sides(x: usize, y: usize) -> [u8; 3] {
    if y < 3 {
        [0, 255, 0]
    } else if x < 10 {
        [255, 0, 0]
    } else if x >= W - 10 {
        [0, 0, 255]
    } else {
        [40; 3]
    }
}

#[test]
fn every_side_shows_its_own_colour() {
    let (mut engine, mut now) = (engine(), 0);
    run(&mut engine, &wire(sides, SDR), 200, &mut now);
    assert_eq!(engine.output().len(), 28 * 3);
    assert_eq!(zone(&engine, 0), [0, 0, 255], "bottom right");
    assert_eq!(zone(&engine, 11), [0, 255, 0], "top");
    assert_eq!(zone(&engine, 23), [255, 0, 0], "bottom left");
    for extra in 24..28 {
        assert_eq!(zone(&engine, extra), [0; 3]);
    }
}

#[test]
fn the_reported_mode_and_the_manual_mode_win() {
    let (mut engine, mut now) = (engine(), 0);
    for (hdr, expected) in [(SDR, Transfer::Sdr), (HDR10, Transfer::Hdr10), (HLG, Transfer::Hlg), (2, Transfer::Hdr10)]
    {
        run(&mut engine, &wire(|_, _| [90; 3], hdr), 1, &mut now);
        assert_eq!(engine.transfer(), expected);
    }
    for (setting, expected) in [(1, Transfer::Sdr), (2, Transfer::Hdr10), (3, Transfer::Hlg)] {
        engine.set(Setting::Hdr, setting);
        run(&mut engine, &wire(|_, _| [90; 3], SDR), 1, &mut now);
        assert_eq!(engine.transfer(), expected);
    }
}

#[test]
fn guesses_hdr_from_the_picture() {
    let (mut engine, mut now) = (engine(), 0);
    // Ordinary white and washed-out colours, as a PQ picture looks when read as ordinary video.
    let hdr = wire(|x, _| if x % 2 == 0 { [146, 144, 140] } else { [130, 100, 70] }, UNKNOWN);
    run(&mut engine, &hdr, 600, &mut now);
    assert_eq!(engine.transfer(), Transfer::Sdr, "too early to tell");
    run(&mut engine, &hdr, 400, &mut now);
    assert_eq!(engine.transfer(), Transfer::Hdr10);
    run(&mut engine, &wire(|_, _| [250, 250, 250], UNKNOWN), 20, &mut now);
    assert_eq!(engine.transfer(), Transfer::Sdr);
}

#[test]
fn a_dark_scene_says_nothing_about_hdr() {
    let (mut engine, mut now) = (engine(), 0);
    run(&mut engine, &wire(|_, _| [30, 28, 25], UNKNOWN), 3_000, &mut now);
    assert_eq!(engine.transfer(), Transfer::Sdr);
}

#[test]
fn black_bars_are_ignored_after_a_moment() {
    let (mut engine, mut now) = (engine(), 0);
    let film = wire(|_, y| if (4..H - 4).contains(&y) { [200, 100, 50] } else { [0; 3] }, SDR);
    run(&mut engine, &film, 30, &mut now);
    assert_eq!(zone(&engine, 11), [0; 3]);
    run(&mut engine, &film, 300, &mut now);
    assert!(zone(&engine, 11)[0] > 100);
    engine.set(Setting::Letterbox, 0);
    run(&mut engine, &film, 300, &mut now);
    assert_eq!(zone(&engine, 11), [0; 3]);
}

#[test]
fn a_dark_scene_does_not_move_the_bars() {
    let (mut engine, mut now) = (engine(), 0);
    run(&mut engine, &wire(|_, _| [200; 3], SDR), 100, &mut now);
    run(&mut engine, &wire(|_, _| [0; 3], SDR), 1_000, &mut now);
    run(&mut engine, &wire(|_, y| if y == 0 { [255; 3] } else { [0; 3] }, SDR), 60, &mut now);
    assert!(zone(&engine, 11)[0] > 50);
}

#[test]
fn a_fade_is_smooth_and_a_cut_is_quick() {
    let (mut engine, mut now) = (engine(), 0);
    run(&mut engine, &wire(|_, _| [100; 3], SDR), 200, &mut now);
    let start = zone(&engine, 11)[1];
    run(&mut engine, &wire(|_, _| [120; 3], SDR), 2, &mut now);
    let slow = zone(&engine, 11)[1];
    assert!(slow <= start + 8, "{start} {slow}");
    run(&mut engine, &wire(|_, _| [255; 3], SDR), 12, &mut now);
    assert!(zone(&engine, 11)[1] > 220, "a cut shows within 200 ms");
}

#[test]
fn a_steady_picture_does_not_flicker() {
    let (mut engine, mut now) = (engine(), 0);
    let dark = wire(|_, _| [22, 20, 18], SDR);
    run(&mut engine, &dark, 400, &mut now);
    let before = zone(&engine, 11);
    for _ in 0..100 {
        run(&mut engine, &dark, 1, &mut now);
        for (a, b) in before.iter().zip(zone(&engine, 11)) {
            assert!(a.abs_diff(b) <= 1);
        }
    }
}

#[test]
fn dithering_keeps_the_average_level() {
    let (mut engine, mut now) = (engine(), 0);
    engine.set(Setting::Saturation, 100);
    let dark = wire(|_, _| [30; 3], SDR);
    run(&mut engine, &dark, 400, &mut now);
    let mut sum = 0;
    for _ in 0..200 {
        now += 8_333;
        engine.push(&parse(&dark), now);
        engine.tick(now);
        sum += zone(&engine, 11)[1] as u32;
    }
    let wanted = 255.0 * (30.0f32 / 255.0).powf(2.2);
    assert!((sum as f32 / 200.0 - wanted).abs() < 0.3, "{sum} {wanted}");
}

#[test]
fn the_strip_goes_dark_without_a_signal() {
    let (mut engine, mut now) = (engine(), u32::MAX - 2_000_000);
    run(&mut engine, &wire(|_, _| [255; 3], SDR), 100, &mut now);
    assert!(engine.has_signal());
    for _ in 0..600 {
        now = now.wrapping_add(8_333);
        engine.tick(now);
    }
    assert!(!engine.has_signal());
    assert!(engine.output().iter().all(|&v| v == 0));
}

#[test]
fn switching_off_fades_to_black() {
    let (mut engine, mut now) = (engine(), 0);
    let white = wire(|_, _| [255; 3], SDR);
    run(&mut engine, &white, 200, &mut now);
    engine.set(Setting::Enabled, 0);
    run(&mut engine, &white, 200, &mut now);
    assert!(engine.output().iter().all(|&v| v == 0));
}

#[test]
fn modes_and_gains_change_the_output() {
    let white = wire(|_, _| [255; 3], SDR);
    let level = |mode: i32, red: i32| {
        let (mut engine, mut now) = (engine(), 0);
        engine.set(Setting::Mode, mode);
        engine.set(Setting::Red, red);
        run(&mut engine, &white, 400, &mut now);
        zone(&engine, 11)
    };
    assert_eq!(level(0, 100), [255; 3]);
    assert_eq!(level(1, 100), [255; 3]);
    assert_eq!(level(2, 100), [51; 3]);
    let warm = level(0, 50);
    assert!((126..=128).contains(&warm[0]) && warm[1] == 255);
}

#[test]
fn every_setting_accepts_its_whole_range() {
    let wire = wire(sides, UNKNOWN);
    for &setting in Setting::ALL {
        let (min, max, default) = setting.range();
        assert!((min..=max).contains(&default));
        for value in [i32::MIN, min, max, i32::MAX] {
            let (mut engine, mut now) = (engine(), 0);
            engine.set(setting, value);
            assert!((min..=max).contains(&engine.get(setting)));
            run(&mut engine, &wire, 3, &mut now);
        }
    }
}

#[test]
fn a_test_pattern_replaces_the_picture_then_ends() {
    let (mut engine, mut now) = (engine(), 0);
    let white = wire(|_, _| [255; 3], SDR);
    run(&mut engine, &white, 200, &mut now);
    engine.test(3, 2, [9, 8, 7], now);
    run(&mut engine, &white, 1, &mut now);
    let lit: Vec<usize> = (0..28).filter(|&i| zone(&engine, i) != [0; 3]).collect();
    assert_eq!((lit, zone(&engine, 3)), (vec![3, 4], [9, 8, 7]));
    engine.test(0, 0, [0; 3], now);
    run(&mut engine, &white, 1, &mut now);
    assert_ne!(zone(&engine, 0), [0; 3]);
    engine.test(60, 99, [1; 3], now);
    for _ in 0..700 {
        now = now.wrapping_add(8_333);
        engine.tick(now);
    }
    engine.push(&parse(&white), now);
    engine.tick(now.wrapping_add(8_333));
    assert_ne!(zone(&engine, 0), [0; 3], "the test ended by itself");
}
