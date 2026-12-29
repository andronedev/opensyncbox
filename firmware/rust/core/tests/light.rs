mod common;

use common::{engine, run, wire, zone};
use opensyncbox_core::ddp;
use opensyncbox_core::engine::Engine;
use opensyncbox_core::settings::Setting;

const SDR: u8 = 0;
const RED: i32 = 0xFF_0000;
/// Zones placed around the picture by default. The last four of the strip stay dark.
const PLACED: usize = 24;

fn wait(engine: &mut Engine, milliseconds: u32, now: &mut u32) {
    for _ in 0..milliseconds / 8 {
        *now = now.wrapping_add(8_000);
        engine.tick(*now);
    }
}

fn plain(engine: &mut Engine, colour: i32) {
    engine.set(Setting::Colour, colour);
    engine.set(Setting::Source, 1);
}

fn live(engine: &mut Engine, offset: u8, rgb: &[u8], now: u32) {
    let mut data = vec![0x41, 1, 1, 1, 0, 0, 0, offset, 0, rgb.len() as u8];
    data.extend(rgb);
    engine.live(&ddp::parse(&data).unwrap(), now);
}

#[test]
fn a_plain_colour_needs_no_signal() {
    let (mut engine, mut now) = (engine(), 0);
    plain(&mut engine, RED);
    wait(&mut engine, 1_500, &mut now);
    assert!(!engine.has_signal());
    for _ in 0..60 {
        wait(&mut engine, 60_000, &mut now);
        assert_eq!(zone(&engine, 0), [255, 0, 0]);
        assert_eq!(zone(&engine, PLACED - 1), [255, 0, 0]);
        assert_eq!(zone(&engine, PLACED), [0; 3], "outside the drawing");
    }
}

#[test]
fn a_plain_colour_ignores_the_picture_and_its_mode() {
    let (mut engine, mut now) = (engine(), 0);
    plain(&mut engine, 0xFF_FFFF);
    engine.set(Setting::Mode, 2);
    engine.set(Setting::Saturation, 0);
    engine.set(Setting::Brightness, 40);
    engine.set(Setting::Blue, 50);
    run(&mut engine, &wire(|_, _| [0, 200, 0], SDR), 200, &mut now);
    assert_eq!(zone(&engine, 5), [102, 102, 51]);
}

#[test]
fn a_dim_plain_colour_does_not_flicker() {
    for brightness in 1..=100 {
        let (mut engine, mut now) = (engine(), 0);
        plain(&mut engine, 0xFF_C87A);
        engine.set(Setting::Brightness, brightness);
        wait(&mut engine, 2_500, &mut now);
        let settled = zone(&engine, 5);
        assert_ne!(settled, [0; 3]);
        for _ in 0..20 {
            wait(&mut engine, 8, &mut now);
            assert_eq!(zone(&engine, 5), settled, "{brightness} %");
        }
    }
}

#[test]
fn going_from_one_thing_to_another_is_an_even_fade() {
    let (mut engine, mut now) = (engine(), 0);
    let white = wire(|_, _| [255; 3], SDR);
    // Game mode is the quickest, and must not make the fade quicker.
    engine.set(Setting::Mode, 1);
    run(&mut engine, &white, 200, &mut now);
    let steps: [&dyn Fn(&mut Engine); 4] =
        [&|e| e.set(Setting::Enabled, 0), &|e| e.set(Setting::Enabled, 1), &|e| plain(e, 0), &|e| {
            e.set(Setting::Source, 0)
        }];
    for (index, step) in steps.iter().enumerate() {
        let mut before = zone(&engine, 5)[0];
        step(&mut engine);
        let mut middle = 0;
        for frame in 0..100 {
            run(&mut engine, &white, 1, &mut now);
            let after = zone(&engine, 5)[0];
            assert!(before.abs_diff(after) <= 8, "step {index}: {before} then {after}");
            before = after;
            if frame == 23 {
                middle = after;
            }
        }
        assert!((110..=145).contains(&middle), "step {index}: {middle} halfway");
        assert_eq!(before, if index % 2 == 0 { 0 } else { 255 });
    }
}

#[test]
fn a_fade_can_have_its_own_length() {
    let (mut engine, mut now) = (engine(), 0);
    plain(&mut engine, RED);
    engine.fade(0);
    wait(&mut engine, 1_000, &mut now);
    engine.set(Setting::Enabled, 0);
    engine.fade(10_000);
    wait(&mut engine, 5_000, &mut now);
    assert!((120..=135).contains(&zone(&engine, 0)[0]), "{:?}", zone(&engine, 0));
    wait(&mut engine, 5_500, &mut now);
    assert_eq!(zone(&engine, 0), [0; 3]);
    engine.set(Setting::Enabled, 1);
    engine.fade(u32::MAX);
    wait(&mut engine, 1_000, &mut now);
}

#[test]
fn the_choice_of_colour_survives_off_and_the_picture() {
    let (mut engine, mut now) = (engine(), 0);
    plain(&mut engine, RED);
    for setting in [Setting::Enabled, Setting::Source] {
        let back = engine.get(setting);
        engine.set(setting, 0);
        wait(&mut engine, 1_500, &mut now);
        assert_eq!(zone(&engine, 0), [0; 3]);
        engine.set(setting, back);
        wait(&mut engine, 1_500, &mut now);
        assert_eq!(zone(&engine, 0), [255, 0, 0]);
    }
}

#[test]
fn live_colours_show_at_the_next_tick_whatever_the_light_does() {
    for (enabled, source) in [(0, 0), (1, 0), (1, 1)] {
        let (mut engine, mut now) = (engine(), 0);
        plain(&mut engine, RED);
        engine.set(Setting::Source, source);
        engine.set(Setting::Enabled, enabled);
        engine.set(Setting::Brightness, 10);
        run(&mut engine, &wire(|_, _| [90, 200, 40], SDR), 100, &mut now);
        for value in [255, 0, 128, 7] {
            live(&mut engine, 3, &[value, 1, 2, 3, 4, value], now);
            for _ in 0..4 {
                wait(&mut engine, 8, &mut now);
                assert_eq!(zone(&engine, 0), [0; 3], "never sent");
                assert_eq!(zone(&engine, 1), [value, 1, 2]);
                assert_eq!(zone(&engine, 2), [3, 4, value]);
            }
        }
    }
}

#[test]
fn the_strip_returns_gently_when_live_colours_stop() {
    let (mut engine, mut now) = (engine(), u32::MAX - 1_000_000);
    plain(&mut engine, RED);
    wait(&mut engine, 1_500, &mut now);
    live(&mut engine, 0, &[0, 0, 200], now);
    wait(&mut engine, 1_960, &mut now);
    assert!(engine.is_live());
    assert_eq!(zone(&engine, 0), [0, 0, 200]);
    let mut before = zone(&engine, 0);
    for _ in 0..200 {
        wait(&mut engine, 8, &mut now);
        let after = zone(&engine, 0);
        assert!(before.iter().zip(after).all(|(a, b)| a.abs_diff(b) <= 6), "{before:?} {after:?}");
        before = after;
    }
    assert!(!engine.is_live());
    assert_eq!(before, [255, 0, 0]);
}

#[test]
fn a_new_stream_forgets_the_previous_one() {
    let (mut engine, mut now) = (engine(), 0);
    live(&mut engine, 30, &[9; 3], now);
    wait(&mut engine, 2_100, &mut now);
    live(&mut engine, 0, &[5; 3], now);
    wait(&mut engine, 8, &mut now);
    assert_eq!((zone(&engine, 0), zone(&engine, 10)), ([5; 3], [0; 3]));
}

#[test]
fn placing_the_strip_wins_over_live_colours() {
    let (mut engine, mut now) = (engine(), 0);
    engine.test(4, 1, [1, 2, 3], now);
    live(&mut engine, 0, &[200; 24], now);
    wait(&mut engine, 8, &mut now);
    assert_eq!((zone(&engine, 0), zone(&engine, 4)), ([0; 3], [1, 2, 3]));
}
