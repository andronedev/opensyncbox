mod common;

use common::{H, W, engine, run, wire};
use opensyncbox_core::ambient::Report;
use opensyncbox_core::engine::Engine;
use opensyncbox_core::settings::Setting;

const SDR: u8 = 0;
const HDR10: u8 = 1;

/// Plays a picture for a while, asking for news once per second as the box does.
fn play(engine: &mut Engine, now: &mut u32, seconds: u32, picture: &[u8]) -> Vec<Report> {
    (0..seconds)
        .filter_map(|_| {
            run(engine, picture, 60, now);
            engine.ambient(*now)
        })
        .collect()
}

/// The last value told of each part.
fn told(reports: &[Report]) -> Report {
    Report {
        left: reports.iter().rev().find_map(|r| r.left),
        right: reports.iter().rev().find_map(|r| r.right),
        brightness: reports.iter().rev().find_map(|r| r.brightness),
    }
}

fn grey(level: u8) -> Vec<u8> {
    wire(|_, _| [level; 3], SDR)
}

#[test]
fn each_colour_comes_from_its_half_of_its_edge() {
    let (mut engine, mut now) = (engine(), 0);
    let picture = wire(
        |x, y| match (x < 5, x >= W - 5, y >= H / 2) {
            (true, _, true) => [200, 30, 0],
            (_, true, false) => [0, 90, 250],
            _ => [255; 3],
        },
        SDR,
    );
    // The middle line belongs to the lower half.
    let last = told(&play(&mut engine, &mut now, 12, &picture));
    let near = |colour: [u8; 3], wanted: [u8; 3]| colour.iter().zip(wanted).all(|(a, b)| a.abs_diff(b) <= 5);
    assert!(near(last.left.unwrap(), [200, 30, 0]), "{last:?}");
    assert!(near(last.right.unwrap(), [0, 90, 250]), "{last:?}");
}

#[test]
fn the_settings_of_the_strip_change_nothing() {
    let picture = wire(|x, _| if x < 20 { [180, 60, 20] } else { [10, 80, 160] }, SDR);
    let read = |change: &dyn Fn(&mut Engine)| {
        let (mut engine, mut now) = (engine(), 0);
        change(&mut engine);
        told(&play(&mut engine, &mut now, 12, &picture))
    };
    let usual = read(&|_| {});
    for (setting, value) in [
        (Setting::Enabled, 0),
        (Setting::Source, 1),
        (Setting::Brightness, 5),
        (Setting::Saturation, 0),
        (Setting::Red, 20),
        (Setting::Mode, 2),
        (Setting::Smoothing, 1000),
        (Setting::Left, 0),
    ] {
        assert_eq!(read(&|engine| engine.set(setting, value)), usual, "{setting:?}");
    }
}

#[test]
fn nothing_is_told_twice_or_more_than_every_two_seconds() {
    let (mut engine, mut now) = (engine(), 0);
    assert_eq!(engine.ambient(now), Some(Report { left: Some([0; 3]), right: Some([0; 3]), brightness: Some(0) }));
    let mut last = now;
    let mut count = 0;
    for i in 0..1_200 {
        let level = if i / 30 % 2 == 0 { 240 } else { 40 };
        run(&mut engine, &grey(level), 1, &mut now);
        if engine.ambient(now).is_some() {
            assert!(now - last >= 2_000_000);
            last = now;
            count += 1;
        }
    }
    assert!((5..=10).contains(&count), "{count} in 20 seconds");
    play(&mut engine, &mut now, 10, &grey(120));
    assert_eq!(play(&mut engine, &mut now, 60, &grey(120)), [], "a picture that does not change");
    assert_eq!(play(&mut engine, &mut now, 10, &grey(122)), [], "a change nobody would see");
}

#[test]
fn black_is_reached_from_any_picture() {
    for level in [255, 60, 20, 8, 4] {
        let (mut engine, mut now) = (engine(), 0);
        play(&mut engine, &mut now, 10, &grey(level));
        let last = told(&play(&mut engine, &mut now, 20, &grey(0)));
        assert!(matches!(last.left, None | Some([0, 0, 0])), "{level}: {last:?}");
        assert!(matches!(last.brightness, None | Some(0)), "{level}: {last:?}");
        assert!(level < 20 || last.left.is_some() && last.brightness.is_some(), "{level}");
    }
}

#[test]
fn without_a_picture_everything_is_black() {
    let (mut engine, mut now) = (engine(), 0);
    play(&mut engine, &mut now, 10, &grey(200));
    for _ in 0..400 {
        now += 8_333;
        engine.tick(now);
    }
    assert_eq!(engine.ambient(now), Some(Report { left: Some([0; 3]), right: Some([0; 3]), brightness: Some(0) }));
}

#[test]
fn brightness_is_the_mean_light_of_the_whole_picture() {
    let read = |picture: &[u8]| {
        let (mut engine, mut now) = (engine(), 0);
        told(&play(&mut engine, &mut now, 15, picture)).brightness.unwrap()
    };
    assert!(read(&grey(255)) >= 980);
    // All of the light comes from the middle, which no edge sees. Too narrow to pass for a film with bars.
    let middle = read(&wire(|x, _| if (14..34).contains(&x) { [255; 3] } else { [0; 3] }, SDR));
    // 42 % of the light, which the eye judges as 67 %.
    assert!((655..=675).contains(&middle), "{middle}");
    // White in HDR10 is code 148. Highlights count as white.
    let hdr = read(&wire(|x, _| [if x < 24 { 148 } else { 255 }; 3], HDR10));
    assert!(hdr >= 960, "{hdr}");
}

#[test]
fn black_bars_do_not_lower_the_brightness() {
    let (mut engine, mut now) = (engine(), 0);
    let film = wire(|_, y| if (4..H - 4).contains(&y) { [255; 3] } else { [0; 3] }, SDR);
    let last = told(&play(&mut engine, &mut now, 15, &film)).brightness.unwrap();
    assert!(last >= 980, "{last}");
}

#[test]
fn a_dark_scene_is_not_taken_for_black() {
    let (mut engine, mut now) = (engine(), 0);
    let last = told(&play(&mut engine, &mut now, 15, &grey(56))).brightness.unwrap();
    assert!((205..=235).contains(&last), "{last}");
}

#[test]
fn dark_scenes_are_told_finely() {
    let (mut engine, mut now) = (engine(), 0);
    let mut told_levels = vec![];
    // From black to 15 %, slowly.
    for level in 0..=39 {
        let picture = grey(level);
        told_levels.extend(play(&mut engine, &mut now, 4, &picture).iter().filter_map(|r| r.brightness));
    }
    assert!(told_levels.is_sorted());
    assert!(*told_levels.last().unwrap() >= 145);
    let widest = told_levels.windows(2).map(|w| w[1] - w[0]).max().unwrap();
    assert!(widest <= 12, "steps of {widest} thousandths");
}
