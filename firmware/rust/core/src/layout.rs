//! Where each zone of the strip sits around the picture, seen from the front of the TV.

use crate::MAX_ZONES;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Side {
    Left,
    Top,
    Right,
    Bottom,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Corner {
    BottomLeft,
    TopLeft,
    TopRight,
    BottomRight,
}

/// One zone: its side and its rank on that side, counted clockwise.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Zone {
    pub side: Side,
    pub index: u8,
}

#[derive(Clone, Copy, Debug)]
pub struct Layout {
    pub left: u8,
    pub top: u8,
    pub right: u8,
    pub bottom: u8,
    pub start: Corner,
    pub clockwise: bool,
    /// Zones left dark before the first lit one.
    pub skip: u8,
    /// Bare part of the first side before the strip, in percent.
    pub start_gap: u8,
    /// Bare part of the last side after the strip, in percent.
    pub end_gap: u8,
}

/// A rectangle of cells, ends excluded.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Area {
    pub x0: usize,
    pub x1: usize,
    pub y0: usize,
    pub y1: usize,
}

impl Area {
    /// The lower half of the left edge and the upper half of the right edge.
    pub fn lower_left_and_upper_right(self, depth: u8) -> [Self; 2] {
        let deep = deep(self.x1 - self.x0, depth);
        let middle = (self.y0 + self.y1) / 2;
        [Self { x1: self.x0 + deep, y0: middle, ..self }, Self { x0: self.x1 - deep, y1: middle, ..self }]
    }
}

/// Cells in `depth` percent of a width or a height.
fn deep(size: usize, depth: u8) -> usize {
    (size * depth as usize).div_ceil(100).clamp(1, size)
}

impl Layout {
    /// The sides and their zones, clockwise from the bottom left corner.
    fn sides(&self) -> [(Side, usize); 4] {
        [
            (Side::Left, self.left as usize),
            (Side::Top, self.top as usize),
            (Side::Right, self.right as usize),
            (Side::Bottom, self.bottom as usize),
        ]
    }

    /// The strip in wiring order. `None` is a zone that stays dark.
    pub fn zones(&self) -> [Option<Zone>; MAX_ZONES] {
        let sides = self.sides();
        let used: usize = sides.iter().map(|s| s.1).sum();
        let first: usize = sides[..self.start as usize].iter().map(|s| s.1).sum();
        let mut zones = [None; MAX_ZONES];
        for (step, slot) in zones.iter_mut().skip(self.skip as usize).take(used).enumerate() {
            let mut at = if self.clockwise { first + step } else { first + 2 * used - 1 - step } % used;
            for (side, count) in sides {
                if at < count {
                    *slot = Some(Zone { side, index: at as u8 });
                    break;
                }
                at -= count;
            }
        }
        zones
    }

    /// The part of a side the strip covers, clockwise, in percent.
    fn covered(&self, side: Side) -> (usize, usize) {
        let sides = self.sides();
        let start = self.start as usize;
        // Going round clockwise from the start corner, the first and the last side that hold zones.
        let mut round = (0..4).map(|step| sides[(start + step) % 4]).filter(|s| s.1 > 0).map(|s| s.0);
        let first = round.next();
        let last = round.next_back().or(first);
        let (before, after) =
            if self.clockwise { (self.start_gap, self.end_gap) } else { (self.end_gap, self.start_gap) };
        let from = if first == Some(side) { before.min(99) as usize } else { 0 };
        let bare = if last == Some(side) { after as usize } else { 0 };
        (from, 100usize.saturating_sub(bare).max(from + 1))
    }

    /// Cells that give a zone its colour. `depth` is a percentage of the picture.
    pub fn area(&self, zone: Zone, picture: Area, depth: u8) -> Area {
        let (w, h) = (picture.x1 - picture.x0, picture.y1 - picture.y0);
        let deep = |size: usize| deep(size, depth);
        let (from, to) = self.covered(zone.side);
        let along = |size: usize, count: u8| {
            let (count, index) = (count as usize, zone.index as usize);
            let edge = |step: usize| size * (from * count + (to - from) * step);
            let start = edge(index) / (100 * count);
            (start, edge(index + 1).div_ceil(100 * count).max(start + 1))
        };
        match zone.side {
            Side::Top => {
                let (a, b) = along(w, self.top);
                Area { x0: picture.x0 + a, x1: picture.x0 + b, y1: picture.y0 + deep(h), ..picture }
            }
            Side::Bottom => {
                let (a, b) = along(w, self.bottom);
                Area { x0: picture.x1 - b, x1: picture.x1 - a, y0: picture.y1 - deep(h), ..picture }
            }
            Side::Left => {
                let (a, b) = along(h, self.left);
                Area { y0: picture.y1 - b, y1: picture.y1 - a, x1: picture.x0 + deep(w), ..picture }
            }
            Side::Right => {
                let (a, b) = along(h, self.right);
                Area { y0: picture.y0 + a, y1: picture.y0 + b, x0: picture.x1 - deep(w), ..picture }
            }
        }
    }
}
