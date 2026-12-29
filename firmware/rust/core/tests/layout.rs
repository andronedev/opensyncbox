use opensyncbox_core::MAX_ZONES;
use opensyncbox_core::layout::{Area, Corner, Layout, Side, Zone};

const PICTURE: Area = Area { x0: 0, x1: 48, y0: 0, y1: 27 };

fn layout(start: Corner, clockwise: bool) -> Layout {
    Layout { left: 6, top: 12, right: 6, bottom: 0, start, clockwise, skip: 0, start_gap: 0, end_gap: 0 }
}

fn order(layout: Layout) -> Vec<Side> {
    let mut sides: Vec<_> = layout.zones().into_iter().flatten().map(|z| z.side).collect();
    sides.dedup();
    sides
}

#[test]
fn follows_the_strip_as_installed() {
    let layout = layout(Corner::BottomRight, false);
    assert_eq!(order(layout), [Side::Right, Side::Top, Side::Left]);
    let zones = layout.zones();
    let first = layout.area(zones[0].unwrap(), PICTURE, 10);
    assert_eq!((first.y1, first.x1), (27, 48), "starts at the bottom right");
    let last = layout.area(zones[23].unwrap(), PICTURE, 10);
    assert_eq!((last.y1, last.x0), (27, 0), "ends at the bottom left");
    assert!(zones[24..].iter().all(Option::is_none), "extra zones stay dark");
}

#[test]
fn starts_from_every_corner() {
    use Corner::*;
    use Side::*;
    assert_eq!(order(layout(BottomLeft, true)), [Left, Top, Right]);
    assert_eq!(order(layout(TopLeft, true)), [Top, Right, Left]);
    assert_eq!(order(layout(TopRight, false)), [Top, Left, Right]);
    let around = Layout { bottom: 12, ..layout(BottomRight, true) };
    assert_eq!(order(around), [Bottom, Left, Top, Right]);
    let back = Layout { bottom: 12, ..layout(BottomLeft, false) };
    assert_eq!(order(back), [Bottom, Right, Top, Left]);
}

#[test]
fn skips_zones_before_the_first_corner() {
    let zones = Layout { skip: 2, ..layout(Corner::BottomRight, false) }.zones();
    assert_eq!(&zones[..2], [None, None]);
    assert_eq!(zones[2].unwrap().side, Side::Right);
}

#[test]
fn zones_cover_their_side_without_a_hole() {
    for count in 1..=32 {
        let layout = Layout { left: count, top: count, right: count, bottom: count, ..layout(Corner::TopLeft, true) };
        for side in [Side::Left, Side::Top, Side::Right, Side::Bottom] {
            let mut seen = [false; 48];
            for index in 0..count {
                let area = layout.area(Zone { side, index }, PICTURE, 10);
                assert!(area.x0 < area.x1 && area.y0 < area.y1 && area.x1 <= 48 && area.y1 <= 27);
                let along = if matches!(side, Side::Top | Side::Bottom) { area.x0..area.x1 } else { area.y0..area.y1 };
                seen[along].fill(true);
            }
            let len = if matches!(side, Side::Top | Side::Bottom) { 48 } else { 27 };
            assert!(seen[..len].iter().all(|&s| s), "{side:?} with {count} zones");
        }
    }
}

#[test]
fn a_strip_that_stops_before_the_corner_reads_the_right_height() {
    let picture = Area { x0: 0, x1: 100, y0: 0, y1: 100 };
    let area = |layout: &Layout, side, index| layout.area(Zone { side, index }, picture, 10);
    // Three sides, 20 % bare above the first corner and 10 % above the last one.
    for (start, clockwise, right, left) in [(Corner::BottomRight, false, 80, 90), (Corner::BottomLeft, true, 90, 80)] {
        let layout = Layout { start_gap: 20, end_gap: 10, ..layout(start, clockwise) };
        assert_eq!((area(&layout, Side::Right, 0).y0, area(&layout, Side::Right, 5).y1), (0, right));
        assert_eq!((area(&layout, Side::Left, 5).y0, area(&layout, Side::Left, 0).y1), (0, left));
        assert_eq!((area(&layout, Side::Top, 0).x0, area(&layout, Side::Top, 11).x1), (0, 100));
    }
    // Four sides, with a strip too short for the bottom: it runs from the right and covers 40 %.
    let layout = Layout { bottom: 5, end_gap: 60, ..layout(Corner::BottomLeft, true) };
    assert_eq!((area(&layout, Side::Bottom, 0).x1, area(&layout, Side::Bottom, 4).x0), (100, 60));
    assert_eq!(area(&layout, Side::Left, 0).y1, 100);
}

#[test]
fn survives_impossible_settings() {
    let only_top = Layout { left: 0, right: 0, start_gap: 90, end_gap: 90, ..layout(Corner::TopLeft, true) };
    for index in 0..12 {
        let area = only_top.area(Zone { side: Side::Top, index }, PICTURE, 10);
        assert!(area.x0 < area.x1 && area.x1 <= 48);
    }
    for skip in [0, 32] {
        for count in [0, 32] {
            let zones = Layout {
                left: count,
                top: count,
                right: count,
                bottom: count,
                skip,
                ..layout(Corner::TopRight, false)
            }
            .zones();
            assert_eq!(zones.len(), MAX_ZONES);
        }
    }
}
