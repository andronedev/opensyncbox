use opensyncbox_core::ONE;
use opensyncbox_core::colour::{Decoder, Transfer, luminance, saturate};

fn near(a: i32, b: f32, tolerance: f32) -> bool {
    (a as f32 / ONE as f32 - b).abs() <= tolerance
}

#[test]
fn white_and_black_stay_neutral() {
    for (transfer, white) in [(Transfer::Sdr, 255), (Transfer::Hdr10, 148), (Transfer::Hlg, 191)] {
        let decoder = Decoder::new(transfer);
        assert_eq!(decoder.decode(&[0; 3]), [0; 3], "{transfer:?}");
        let [r, g, b] = decoder.decode(&[white; 3]);
        assert!(near(r, 1.0, 0.04), "{transfer:?} {r}");
        assert!((r - g).abs() < ONE / 100 && (g - b).abs() < ONE / 100, "{transfer:?} {r} {g} {b}");
    }
}

#[test]
fn light_never_decreases_with_the_code() {
    for transfer in [Transfer::Sdr, Transfer::Hdr10, Transfer::Hlg] {
        let decoder = Decoder::new(transfer);
        let grey: Vec<_> = (0..=255).map(|v| luminance(decoder.decode(&[v; 3]))).collect();
        assert!(grey.is_sorted(), "{transfer:?}");
        assert!(grey[255] <= ONE);
    }
}

#[test]
fn hdr10_matches_the_standard() {
    // ST 2084: code 0.5081 is 100 cd/m².
    let [r, ..] = Decoder::new(Transfer::Hdr10).decode(&[130; 3]);
    assert!(near(r, 100.0 / 203.0, 0.02), "{r}");
}

#[test]
fn a_highlight_keeps_its_hue() {
    let [r, g, b] = Decoder::new(Transfer::Hdr10).decode(&[200, 150, 100]);
    assert_eq!(r, ONE);
    assert!(g < ONE / 2 && b < g, "{r} {g} {b}");
}

#[test]
fn saturation_goes_from_grey_to_vivid() {
    let colour = [8000, 4000, 2000];
    assert_eq!(saturate(colour, 100), colour);
    let [r, g, b] = saturate(colour, 0);
    assert!(r == g && g == b);
    let vivid = saturate(colour, 200);
    assert!(vivid[0] > 8000 && vivid[2] < 2000);
}
