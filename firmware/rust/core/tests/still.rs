mod common;

use common::{H, W, engine, parse, run, wire};
use opensyncbox_core::engine::Engine;

const SDR: u8 = 0;

fn scene(x: usize, y: usize) -> [u8; 3] {
    [(x * 5) as u8, (y * 9) as u8, 120]
}

/// The scene with up to `level` levels of noise, different in every cell and frame.
fn noisy(seed: usize, level: usize) -> Vec<u8> {
    wire(
        |x, y| {
            let noise = (x * 31 + y * 17 + seed * 7919) * 2_654_435_761 % 4_294_967_296 / 65_536;
            let noise = (noise % (2 * level + 1)) as i32 - level as i32;
            scene(x, y).map(|c| (c as i32 + noise).clamp(0, 255) as u8)
        },
        SDR,
    )
}

/// The scene with a square of `size` cells made `change` levels brighter.
fn spot(at: usize, size: usize, change: u8) -> Vec<u8> {
    wire(
        |x, y| {
            if (at..at + size).contains(&x) && y < size {
                scene(x, y).map(|c| c.saturating_add(change))
            } else {
                scene(x, y)
            }
        },
        SDR,
    )
}

/// Plays frames at 60 per second and tells how many of them were called still.
fn play(engine: &mut Engine, now: &mut u32, frames: usize, picture: impl Fn(usize) -> Vec<u8>) -> usize {
    (0..frames)
        .filter(|&i| {
            run(engine, &picture(i), 1, now);
            engine.is_still()
        })
        .count()
}

#[test]
fn a_pause_is_seen_after_a_second_and_a_half() {
    let (mut engine, mut now) = (engine(), 0);
    assert_eq!(play(&mut engine, &mut now, 300, |i| spot(i % 40, 3, 60)), 0);
    assert_eq!(play(&mut engine, &mut now, 88, |_| wire(scene, SDR)), 0);
    let still = play(&mut engine, &mut now, 100, |_| wire(scene, SDR));
    assert!((95..=99).contains(&still), "{still}");
}

#[test]
fn movement_ends_it_at_once() {
    let (mut engine, mut now) = (engine(), 0);
    play(&mut engine, &mut now, 200, |_| wire(scene, SDR));
    assert!(engine.is_still());
    assert_eq!(play(&mut engine, &mut now, 60, |i| spot(i / 4, 2, 20)), 1);
}

#[test]
fn capture_noise_is_not_movement() {
    let (mut engine, mut now) = (engine(), 0);
    play(&mut engine, &mut now, 120, |i| noisy(i, 1));
    assert_eq!(play(&mut engine, &mut now, 1_000, |i| noisy(i, 1)), 1_000);
}

#[test]
fn one_bad_frame_or_one_bad_cell_is_not_movement() {
    let (mut engine, mut now) = (engine(), 0);
    play(&mut engine, &mut now, 120, |_| wire(scene, SDR));
    assert_eq!(play(&mut engine, &mut now, 300, |i| spot(5, if i % 50 == 0 { 12 } else { 1 }, 90)), 300);
}

#[test]
fn a_film_at_24_images_per_second_is_never_still() {
    let (mut engine, mut now) = (engine(), 0);
    assert_eq!(play(&mut engine, &mut now, 600, |i| spot(i * 24 / 60 % 40, 2, 15)), 0);
}

#[test]
fn a_slow_fade_is_movement() {
    let (mut engine, mut now) = (engine(), 0);
    let fade = |i: usize| wire(|x, y| scene(x, y).map(|c| (c as usize + i / 15).min(255) as u8), SDR);
    assert_eq!(play(&mut engine, &mut now, 900, fade), 0, "four levels per second");
}

#[test]
fn slow_drift_of_the_converters_does_not_end_a_long_pause() {
    let (mut engine, mut now) = (engine(), 0);
    play(&mut engine, &mut now, 120, |_| wire(|_, _| [100; 3], SDR));
    let drift = |i: usize| wire(|_, _| [100 + (i / 600) as u8; 3], SDR);
    assert_eq!(play(&mut engine, &mut now, 12_000, drift), 12_000, "one level every 10 seconds");
}

#[test]
fn it_stays_still_past_the_wrap_of_the_clock() {
    let (mut engine, mut now) = (engine(), 0);
    let picture = wire(scene, SDR);
    // A frame every 0.9 s for more than 71 minutes.
    let mut still = 0;
    for _ in 0..5_500 {
        engine.push(&parse(&picture), now);
        engine.tick(now);
        still += usize::from(engine.is_still());
        now = now.wrapping_add(900_000);
    }
    assert_eq!(still, 5_498);
}

#[test]
fn without_a_signal_nothing_is_still() {
    let (mut engine, mut now) = (engine(), 0);
    run(&mut engine, &wire(scene, SDR), 200, &mut now);
    assert!(engine.is_still());
    for _ in 0..200 {
        now += 8_333;
        engine.tick(now);
    }
    assert!(!engine.has_signal() && !engine.is_still());
    run(&mut engine, &wire(scene, SDR), 60, &mut now);
    assert!(!engine.is_still(), "counts again from the return of the signal");
}

#[test]
fn the_junk_column_of_the_stock_firmware_is_ignored() {
    use opensyncbox_core::frame::STOCK_LEN;
    let (mut engine, mut now) = (engine(), 0);
    let picture = |i: usize| (0..STOCK_LEN).map(|at| if at / 3 % 16 == 15 { (i * 40) as u8 } else { 90 }).collect();
    assert!(play(&mut engine, &mut now, 200, picture) > 90);
    assert_eq!(W * H, 1296);
}
