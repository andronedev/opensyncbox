// The page of the box. It only talks to the box: GET /live, POST /set and POST /test.
const IDS = [
  "left", "top", "right", "bottom", "startCorner", "clockwise", "skip", "stripZones", "colourOrder", "mode", "hdr",
  "brightness", "saturation", "depth", "red", "green", "blue", "letterbox", "smoothing", "enabled", "startGap", "endGap",
  "source", "colour",
];
const BRIGHTNESS = ["brightness", 1, 100, "%"];
const LOOK = [["saturation", 0, 200, "%"], ["smoothing", 0, 1000, "ms"], ["depth", 1, 40, "%"]];
const HAND = [
  ["startCorner", "corners"], ["clockwise", "directions"], ["left", 0, 32, ""], ["top", 0, 32, ""], ["right", 0, 32, ""],
  ["bottom", 0, 32, ""], ["startGap", 0, 90, "%"], ["endGap", 0, 90, "%"], ["skip", 0, 32, ""], ["stripZones", 1, 64, ""],
];
const FINE = [
  ["hdr", "hdrs"], ["letterbox"], ["colourOrder", ORDERS], ["red", 0, 100, "%"], ["green", 0, 100, "%"], ["blue", 0, 100, "%"],
];
const TITLES = { left: 0, top: 1, right: 2, bottom: 3, clockwise: "direction" };

const POLL_MS = 250;
const TEST_REPEAT_MS = 2000;
// How long our own change wins over what the box still reports.
const SETTLE_MS = 1500;
const DONE_MS = 2500;
const TV = { x: 140, y: 90, w: 720, h: 405 };
const WHITE = "ffffff";
const PURE = ["ff0000", "00ff00", "0000ff"];

const $ = (id) => document.getElementById(id);
const make = (tag, props = {}, ...children) => {
  const element = Object.assign(document.createElement(tag), props);
  element.append(...children);
  return element;
};

let language = localStorage.language ?? (navigator.language.startsWith("fr") ? "fr" : "en");
let words = WORDS[language];
let live = null;
let failures = 0;
let settings = null;
const changed = {};
let wizard = null;
let history = [];
let doneAt = -Infinity;

/* Talking to the box, one request at a time. A newer value replaces one still waiting. */

const waiting = new Map();
let sending = false;

async function send(key, url) {
  waiting.set(key, url);
  if (sending) return;
  sending = true;
  while (waiting.size > 0) {
    const [next, target] = waiting.entries().next().value;
    waiting.delete(next);
    await fetch(target, { method: "POST" }).catch(() => {});
  }
  sending = false;
}

function set(name, value) {
  settings[name] = value;
  changed[name] = performance.now();
  send(name, `/set?id=${IDS.indexOf(name)}&value=${value}`);
  render();
}

let pattern = null;

function light(first, count, colour = WHITE) {
  pattern = count > 0 ? [first, count, colour] : null;
  send("test", `/test?first=${first}&count=${count}&colour=${colour}`);
}

setInterval(() => pattern && light(...pattern), TEST_REPEAT_MS);

async function poll() {
  if (!document.hidden) {
    try {
      const answer = await fetch("/live", { signal: AbortSignal.timeout(4000) });
      if (!answer.ok) throw new Error(answer.status);
      live = await answer.json();
      failures = 0;
      const now = performance.now();
      settings ??= {};
      IDS.forEach((name, id) => {
        if (!(now - changed[name] < SETTLE_MS)) settings[name] = live.settings[id];
      });
    } catch {
      failures++;
    }
    render();
  }
  setTimeout(poll, failures > 0 ? 1000 : POLL_MS);
}

/* Controls */

const updates = [];

function control([name, ...kind]) {
  const title = () => (typeof TITLES[name] === "number" ? words.sides[TITLES[name]] : words[TITLES[name] ?? name]);
  const label = make("span");
  let input;
  let output = "";
  if (kind.length === 0) {
    input = make("input", { type: "checkbox" });
    input.setAttribute("role", "switch");
    input.onchange = () => set(name, Number(input.checked));
    updates.push(() => ((label.textContent = title()), (input.checked = settings[name] === 1)));
  } else if (kind.length === 1) {
    input = make("select");
    input.onchange = () => set(name, Number(input.value));
    updates.push(() => {
      label.textContent = title();
      const options = Array.isArray(kind[0]) ? kind[0] : words[kind[0]];
      if (input.options[0]?.text !== options[0]) input.replaceChildren(...options.map((text, i) => new Option(text, i)));
      input.value = settings[name];
    });
  } else {
    const [min, max, unit] = kind;
    [input, output] = slider(min, max, unit);
    input.oninput = () => set(name, Number(input.value));
    updates.push(() => ((label.textContent = title()), input.show(settings[name])));
  }
  return make("label", { className: "line" }, label, output, input);
}

function slider(min, max, unit) {
  const input = make("input", { type: "range", min, max });
  const output = make("output");
  input.show = (value) => {
    input.value = value;
    input.style.setProperty("--fill", `${((value - input.min) / (input.max - input.min)) * 100}%`);
    output.textContent = unit ? `${value} ${unit}` : value;
  };
  return [input, output];
}

function choices(name, texts) {
  const group = make("div", { className: "choices" });
  WORDS.en[texts].forEach((_, value) => {
    const input = make("input", { type: "radio", name, onchange: () => set(name, value) });
    const text = make("span");
    group.append(make("label", {}, input, text));
    updates.push(() => ((text.textContent = words[texts][value]), (input.checked = settings[name] === value)));
  });
  return group;
}

function colourPicker() {
  const input = make("input", { type: "color", oninput: () => set("colour", parseInt(input.value.slice(1), 16)) });
  const label = make("span");
  updates.push(() => {
    label.textContent = words.colour;
    input.value = `#${settings.colour.toString(16).padStart(6, "0")}`;
  });
  return make("label", { className: "line" }, label, input);
}

/* The drawing */

function shape(zone, distance, thickness, trim) {
  const along = zone.side % 2 === 1 ? TV.w : TV.h;
  const start = zone.from * along + trim;
  const length = Math.max((zone.to - zone.from) * along - 2 * trim, 2);
  switch (zone.side) {
    case 0: return [TV.x - distance - thickness, TV.y + TV.h - start - length, thickness, length];
    case 1: return [TV.x + start, TV.y - distance - thickness, length, thickness];
    case 2: return [TV.x + TV.w + distance, TV.y + start, thickness, length];
    default: return [TV.x + TV.w - start - length, TV.y + TV.h + distance, length, thickness];
  }
}

function paint(group, zones, colour, ...size) {
  while (group.childElementCount < zones.length) group.append(document.createElementNS("http://www.w3.org/2000/svg", "rect"));
  while (group.childElementCount > zones.length) group.lastChild.remove();
  zones.forEach((zone, i) => {
    const rect = group.children[i];
    const [x, y, width, height] = shape(zone, ...size);
    for (const [name, value] of Object.entries({ x, y, width, height, rx: 4 })) rect.setAttribute(name, value);
    rect.setAttribute("fill", colour(zone));
  });
}

function draw() {
  const plan = { ...settings, ...wizard?.plan };
  const zones = wizard && !wizard.plan ? [] : placeZones(plan);
  const colour = (zone) => {
    if (wizard?.step === "gaps") return "#ffdca6";
    if (wizard?.plan && !wizard.colour) return "#6d6452";
    return `#${live?.strip.slice(zone.at * 6, zone.at * 6 + 6) || "000000"}`;
  };
  paint($("glow"), zones, (zone) => brighten(colour(zone)), -26, 62, -8);
  paint($("leds"), zones, (zone) => brighten(colour(zone), "#3b455f"), 12, 7, 2);
}

/** LEDs look much brighter on a wall than the same numbers on a screen. */
function brighten(colour, dark = "none") {
  const parts = [1, 3, 5].map((i) => parseInt(colour.slice(i, i + 2), 16) / 255);
  if (Math.max(...parts) === 0) return dark;
  return `rgb(${parts.map((part) => Math.round(255 * part ** 0.45)).join(" ")})`;
}

/* Placing the strip: the box lights a piece, the user shows where it is. */

const middle = () => wizard.at;
const lastZone = () => settings.stripZones - 1;

const STEPS = {
  sides: {
    say: () => words.askSides,
    enter: () => light(0, 0),
    answers: () => [
      [words.three, () => go("start", { around: false })],
      [words.four, () => go("start", { around: true })],
    ],
  },
  start: {
    say: () => words.askStart,
    enter: () => light(middle(), 1),
    move: true,
    corners: () => (wizard.around ? [0, 1, 2, 3] : [0, 3]),
    corner: (corner) => {
      const found = { corner, skip: wizard.at, marks: [] };
      // On three sides, the strip can only go up from a bottom corner.
      if (wizard.around) go("direction", found);
      else follow({ ...found, clockwise: corner === 0 });
    },
  },
  direction: {
    say: () => words.askDirection,
    enter: () => light(wizard.skip, 5),
    corners: () => [(wizard.corner + 1) % 4, (wizard.corner + 3) % 4],
    corner: (corner) => follow({ clockwise: corner === (wizard.corner + 1) % 4 }),
  },
  corner: {
    say: () => words.askCorner(words.corners[target()]),
    enter: () => light(middle(), 1),
    move: true,
    goal: () => target(),
    answers: () => [
      [words.isCorner, () => follow({ marks: [...wizard.marks, wizard.at] }), "main"],
      [words.stopsHere, () => finishStrip()],
    ],
  },
  end: {
    say: () => words.askEnd,
    enter: () => light(middle(), 1),
    move: true,
    answers: () => [[words.isEnd, () => finishStrip(), "main"]],
  },
  gaps: {
    say: () => words.askGaps,
    enter: () => light(wizard.skip, wizard.marks.at(-1) - wizard.skip + 1, "a08860"),
    ends: true,
    answers: () => [[words.yes, () => go("red", { colour: true }), "main"]],
  },
  red: {
    say: () => words.askColour,
    enter: () => light(...used(), PURE[0]),
    answers: () => colours((seen) => go("green", { seen })),
  },
  green: {
    say: () => (wizard.again ? words.sameColour : words.askColourAgain),
    enter: () => light(...used(), PURE[1]),
    answers: () => colours((seen) => (seen === wizard.seen ? go("red", { again: true }) : finish(seen))),
  },
};

const target = () => cornerAfter(wizard.corner, wizard.clockwise, wizard.marks.length);

function used() {
  const { skip, left, top, right, bottom } = { ...settings, ...wizard.plan };
  return [skip, left + top + right + bottom];
}

function colours(answer) {
  return words.colours.map((name, seen) => [name, () => answer(seen), "colour", ["#ff3b30", "#34d158", "#2f7bff"][seen]]);
}

function go(step, found = {}) {
  if (wizard) history.push(wizard);
  wizard = { at: 0, ...wizard, ...found, step };
  show();
}

/** Moves the light to a likely place on the next side. */
function follow(found) {
  const next = { ...wizard, ...found };
  const { corner, clockwise, skip, marks, around } = next;
  const order = sideOrder(corner, clockwise);
  const from = marks.at(-1) ?? skip - 1;
  const side = order[marks.length];
  const opposite = marks.length >= 2 ? marks[marks.length - 2] - (marks[marks.length - 3] ?? skip - 1) : 0;
  const first = marks.length === 1 ? Math.round(((marks[0] - skip + 1) * LENGTHS[side]) / LENGTHS[order[0]]) : 0;
  const guess = opposite || first || settings[SIDES[side]] || 6;
  const at = Math.min(from + guess, lastZone());
  const plan = marks.length > 0 ? planStrip(next) : undefined;
  if (from >= lastZone()) return finishStrip(marks);
  go(marks.length === (around ? 3 : 2) ? "end" : "corner", { ...found, at, plan });
}

function finishStrip(marks = [...wizard.marks, wizard.at]) {
  go("gaps", { marks, plan: planStrip({ ...wizard, marks }) });
}

function finish(seenGreen) {
  const plan = { ...wizard.plan, colourOrder: findOrder(settings.colourOrder, wizard.seen, seenGreen) };
  leave();
  doneAt = performance.now();
  for (const [name, value] of Object.entries(plan)) if (settings[name] !== value) set(name, value);
  render();
}

function leave() {
  wizard = null;
  history = [];
  light(0, 0);
  show();
}

function show() {
  const step = wizard && STEPS[wizard.step];
  $("wizard").hidden = !wizard;
  $("settings").hidden = Boolean(wizard);
  $("corners").replaceChildren();
  if (step) {
    step.enter();
    $("answers").replaceChildren(
      ...(step.answers?.() ?? []).map(([text, onclick, className = "", seen]) => {
        const button = make("button", { type: "button", textContent: text, onclick, className });
        if (seen) button.style.setProperty("--seen", seen);
        return button;
      }),
    );
    $("mover").hidden = !step.move;
    $("light").max = settings.stripZones - 1;
    $("ends").replaceChildren(...(step.ends ? ends() : []));
    const goal = step.goal?.();
    for (const corner of step.corners?.() ?? (goal === undefined ? [] : [goal])) {
      const button = make("button", { type: "button", onclick: () => step.corner(corner) });
      button.disabled = goal !== undefined;
      button.className = goal === undefined ? "" : "goal";
      button.setAttribute("aria-label", words.corners[corner]);
      button.style.left = `${(corner < 2 ? TV.x : TV.x + TV.w) / 10}%`;
      button.style.top = `${(corner % 3 === 0 ? TV.y + TV.h : TV.y) / 6}%`;
      $("corners").append(button);
    }
    $("stage").scrollIntoView({ block: "nearest" });
  }
  render();
}

function ends() {
  const { corner, clockwise, skip, marks, plan } = wizard;
  const last = cornerAfter(corner, clockwise, marks.length - 1);
  return [["startGap", corner, skip], ["endGap", last, marks.at(-1)]].map(([name, where, zone]) => {
    const [input, output] = slider(0, 90, "%");
    input.show(plan[name]);
    input.oninput = () => {
      plan[name] = Number(input.value);
      input.show(plan[name]);
      light(zone, 1);
      render();
    };
    const title = corner === last ? words[name] : words.gapAt(words.corners[where]);
    return make("label", { className: "line" }, make("span", { textContent: title }), output, input);
  });
}

function move(at) {
  wizard.at = Math.min(Math.max(at, wizard.marks?.length ? wizard.marks.at(-1) + 1 : (wizard.skip ?? 0)), lastZone());
  light(wizard.at, 1);
  render();
}

/* Everything that follows the state */

function screen() {
  if (failures > 2) return words.offline;
  if (!live) return words.connecting;
  if (wizard) return STEPS[wizard.step].say();
  if (performance.now() - doneAt < DONE_MS) return words.done;
  if (live.live) return words.network;
  if (!settings.enabled) return words.off;
  if (settings.source === 1) return words.plain;
  if (!live.signal) return words.noPicture;
  const size = live.width >= 3840 ? "4K" : `${live.height}p`;
  return [`${size}${["", " HDR", " HLG"][live.hdr]}`, words.rate(live.rate)];
}

function render() {
  const [say, hint] = screen();
  if ($("say").textContent !== say) $("say").textContent = say;
  if ($("hint").textContent !== hint) $("hint").textContent = hint;
  if (!settings) return;
  $("settings").inert = failures > 2;
  updates.forEach((update) => update());
  $("plain").hidden = settings.source === 0;
  $("follow").hidden = settings.source === 1;
  if (wizard) {
    $("light").value = wizard.at;
    $("light").style.setProperty("--fill", `${(wizard.at / lastZone()) * 100}%`);
  }
  $("summary").textContent = words.used(placeZones(settings).length, settings.stripZones);
  $("rejected").textContent = words.rejected(live.rejected);
  draw();
}

function speak() {
  document.documentElement.lang = language;
  words = WORDS[language];
  $("language").textContent = words.other;
  $("language").lang = language === "fr" ? "en" : "fr";
  for (const element of document.querySelectorAll("[data-t]")) element.textContent = words[element.dataset.t];
  for (const element of document.querySelectorAll("[data-t-label]")) element.setAttribute("aria-label", words[element.dataset.tLabel]);
  show();
}

$("source").append(choices("source", "sources"));
$("plain").append(colourPicker());
$("bright").append(control(BRIGHTNESS));
$("mode").append(choices("mode", "modes"));
$("look").append(...LOOK.map(control));
$("hand").append(...HAND.map(control));
$("fine").append(...FINE.map(control));
const power = document.querySelector("[data-setting=enabled]");
power.onchange = () => set("enabled", Number(power.checked));
updates.push(() => (power.checked = settings.enabled === 1));
$("language").onclick = () => {
  localStorage.language = language = language === "fr" ? "en" : "fr";
  speak();
};
$("place").onclick = () => go("sides");
$("colours").onclick = () => go("red", { colour: true });
$("back").onclick = () => {
  wizard = history.pop() ?? null;
  if (wizard) show();
  else leave();
};
$("cancel").onclick = leave;
$("light").oninput = () => move(Number($("light").value));
for (const button of document.querySelectorAll("[data-move]")) button.onclick = () => move(wizard.at + Number(button.dataset.move));
speak();
poll();
