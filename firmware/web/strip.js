// Where the strip runs around the TV. Side n goes clockwise from corner n to corner n + 1, starting at the bottom left,
// as in firmware/rust/core/src/layout.rs.
const SIDES = ["left", "top", "right", "bottom"];
const LENGTHS = [9, 16, 9, 16];
const ORDERS = ["RGB", "RBG", "GRB", "GBR", "BRG", "BGR"];

/** The four sides in the order the strip meets them. */
const sideOrder = (corner, clockwise) => [0, 1, 2, 3].map((step) => (clockwise ? corner + step : corner + 3 - step) % 4);

/** The corner where the strip leaves the side it meets at `step`. */
const cornerAfter = (corner, clockwise, step) => (clockwise ? corner + step + 1 : corner + 3 - step) % 4;

/** Every lit zone: its place on the strip, its side, and the part of that side it covers, clockwise from 0 to 1. */
function placeZones(settings) {
  const { startCorner, clockwise, skip, stripZones, startGap, endGap } = settings;
  const order = sideOrder(startCorner, clockwise).filter((side) => settings[SIDES[side]] > 0);
  const zones = [];
  let at = skip;
  order.forEach((side, step) => {
    const count = settings[SIDES[side]];
    const before = step === 0 ? startGap / 100 : 0;
    const after = step === order.length - 1 ? endGap / 100 : 0;
    const covered = Math.max(1 - before - after, 0.01);
    for (let i = 0; i < count; i++, at++) {
      const from = before + (covered * i) / count;
      const to = from + covered / count;
      if (at < stripZones) zones.push({ at, side, from: clockwise ? from : 1 - to, to: clockwise ? to : 1 - from });
    }
  });
  return zones;
}

/**
 * Settings from what the user showed: the corner of the first zone, the direction, and the last zone of each side in
 * turn. The zones all have the same length, so the sides between two corners tell how far the other two reach.
 */
function planStrip({ corner, clockwise, skip, marks }) {
  const plan = { startCorner: corner, clockwise: Number(clockwise), skip, startGap: 0, endGap: 0 };
  for (const side of SIDES) plan[side] = 0;
  const order = sideOrder(corner, clockwise);
  marks.forEach((mark, step) => (plan[SIDES[order[step]]] = mark - (step === 0 ? skip - 1 : marks[step - 1])));

  const whole = order.slice(1, marks.length - 1);
  if (whole.length === 0) return plan;
  const sum = (sides, value) => sides.reduce((total, side) => total + value(side), 0);
  const zone = sum(whole, (side) => LENGTHS[side]) / sum(whole, (side) => plan[SIDES[side]]);
  const gap = (side) => {
    const bare = LENGTHS[side] - plan[SIDES[side]] * zone;
    // Less than half a zone is only rounding.
    return bare < zone / 2 ? 0 : Math.min(Math.round((100 * bare) / LENGTHS[side]), 90);
  };
  plan.startGap = gap(order[0]);
  plan.endGap = gap(order[marks.length - 1]);
  return plan;
}

/** The colour order of the strip, from the colours seen (0 to 2) while the box was asked for red, then green. */
function findOrder(current, seenRed, seenGreen) {
  const seen = { R: seenRed, G: seenGreen, B: 3 - seenRed - seenGreen };
  return ORDERS.indexOf([...ORDERS[current]].map((asked) => "RGB"[seen[asked]]).join(""));
}
