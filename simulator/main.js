import { Box, HEIGHT, WIDTH } from "./box.js";
import { SCENES } from "./scenes.js";

const LOOK = [
  ["enabled", "On"],
  ["source", "Shows", ["Picture", "Plain colour"]],
  ["colour", "Colour"],
  ["mode", "Mode", ["Film", "Game", "Night"]],
  ["hdr", "HDR", ["Automatic", "SDR", "HDR10", "HLG"]],
  ["brightness", "Brightness"],
  ["saturation", "Saturation"],
  ["smoothing", "Extra smoothing"],
  ["depth", "Depth"],
  ["red", "Wall red"],
  ["green", "Wall green"],
  ["blue", "Wall blue"],
  ["letterbox", "Ignore bars"],
];
const LAYOUT = [
  ["left", "Left"],
  ["top", "Top"],
  ["right", "Right"],
  ["bottom", "Bottom"],
  ["startCorner", "Start corner", ["Bottom left", "Top left", "Top right", "Bottom right"]],
  ["clockwise", "Clockwise"],
  ["skip", "Dark first zones"],
  ["stripZones", "Zones on strip"],
];

const $ = (id) => document.getElementById(id);
const wall = $("wall").getContext("2d");
const strip = $("strip").getContext("2d");
const picture = new OffscreenCanvas(480, 270).getContext("2d");
const grid = new OffscreenCanvas(WIDTH, HEIGHT).getContext("2d", { willReadFrequently: true });
grid.imageSmoothingQuality = "high";

const box = await Box.load(await (await fetch("opensyncbox.wasm")).arrayBuffer());
window.box = box;
const video = Object.assign(document.createElement("video"), { loop: true, muted: true, playsInline: true });
let videoUrl = null;
let refused = 0;

for (const name of Object.keys(SCENES)) $("scene").append(new Option(name));
for (const [name, title, options] of LOOK) $("look").append(control(name, title, options));
for (const [name, title, options] of LAYOUT) $("layout").append(control(name, title, options));

function control(name, title, options) {
  const label = document.createElement("label");
  const [min, max] = box.range(name);
  const value = box.get(name);
  let input;
  if (options) {
    input = document.createElement("select");
    options.forEach((text, i) => input.append(new Option(text, i)));
    input.value = value;
  } else if (name === "colour") {
    input = Object.assign(document.createElement("input"), { type: "color", value: `#${value.toString(16).padStart(6, "0")}` });
  } else if (max === 1) {
    input = Object.assign(document.createElement("input"), { type: "checkbox", checked: value === 1 });
  } else {
    input = Object.assign(document.createElement("input"), { type: "range", min, max, value });
  }
  input.id = name;
  const output = document.createElement("output");
  const show = () => (output.value = input.type === "range" ? input.value : "");
  input.addEventListener("input", () => {
    const value = { checkbox: Number(input.checked), color: parseInt(input.value.slice(1), 16) }[input.type];
    box.set(name, value ?? Number(input.value));
    show();
  });
  show();
  label.append(title, input);
  if (input.type === "range") label.append(output);
  return label;
}

$("damage").addEventListener("input", (event) => (event.target.nextElementSibling.value = event.target.value));
$("damage").nextElementSibling.value = 0;
$("scene").addEventListener("change", () => {
  video.pause();
  video.removeAttribute("src");
  $("video").value = "";
});
$("video").addEventListener("change", (event) => {
  const [file] = event.target.files;
  if (!file) return;
  if (videoUrl) URL.revokeObjectURL(videoUrl);
  videoUrl = URL.createObjectURL(file);
  video.src = videoUrl;
  video.play();
});

const toLinear = (v) => (v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4);

/** What an HDR10 player sends for an ordinary picture: BT.2020 primaries, PQ curve, white at 203 cd/m². */
function toHdr10(cells) {
  const pq = (light) => {
    const y = (Math.max(light, 0) * 203 / 10000) ** 0.1593017578125;
    return Math.round(255 * ((0.8359375 + 18.8515625 * y) / (1 + 18.6875 * y)) ** 78.84375);
  };
  for (let i = 0; i < cells.length; i += 3) {
    const [r, g, b] = [cells[i], cells[i + 1], cells[i + 2]].map((v) => toLinear(v / 255));
    cells[i] = pq(0.6274 * r + 0.3293 * g + 0.0433 * b);
    cells[i + 1] = pq(0.0691 * r + 0.9195 * g + 0.0114 * b);
    cells[i + 2] = pq(0.0164 * r + 0.088 * g + 0.8956 * b);
  }
}

function drawPicture(seconds) {
  const { width: w, height: h } = picture.canvas;
  picture.fillStyle = "#000";
  picture.fillRect(0, 0, w, h);
  picture.save();
  const visible = h * Number($("bars").value);
  picture.beginPath();
  picture.rect(0, (h - visible) / 2, w, visible);
  picture.clip();
  if (video.currentSrc && video.readyState >= 2 && video.hasAttribute("src")) picture.drawImage(video, 0, 0, w, h);
  else SCENES[$("scene").value](picture, w, h, seconds);
  picture.restore();
}

function readCells() {
  grid.drawImage(picture.canvas, 0, 0, WIDTH, HEIGHT);
  const { data } = grid.getImageData(0, 0, WIDTH, HEIGHT);
  const cells = new Uint8Array(WIDTH * HEIGHT * 3);
  for (let i = 0; i < WIDTH * HEIGHT; i++) cells.set(data.subarray(i * 4, i * 4 + 3), i * 3);
  return cells;
}

/** Zones along the sides in wiring order, as points on the outline of the TV. */
function zonePositions(tv) {
  const sides = ["left", "top", "right", "bottom"].map((name) => box.get(name));
  const points = [];
  sides.forEach((count, side) => {
    for (let i = 0; i < count; i++) {
      const at = (i + 0.5) / count;
      points.push([
        [tv.x, tv.y + tv.h * (1 - at)],
        [tv.x + tv.w * at, tv.y],
        [tv.x + tv.w, tv.y + tv.h * at],
        [tv.x + tv.w * (1 - at), tv.y + tv.h],
      ][side]);
    }
  });
  const first = sides.slice(0, box.get("startCorner")).reduce((a, b) => a + b, 0);
  const ordered = points.map((_, step) =>
    points[(box.get("clockwise") ? first + step : first + 2 * points.length - 1 - step) % points.length]);
  return [...Array(box.get("skip")).fill(null), ...ordered];
}

// The strip is linear, the screen is not.
const css = ([r, g, b], alpha = 1) =>
  `rgb(${[r, g, b].map((v) => Math.round(255 * (v / 255) ** (1 / 2.2))).join(" ")} / ${alpha})`;

function drawRoom() {
  const { width: w, height: h } = wall.canvas;
  const tv = { x: w * 0.2, y: h * 0.2, w: w * 0.6, h: w * 0.6 * 9 / 16 };
  const colours = box.colours();
  const zone = (i) => colours.subarray(i * 3, i * 3 + 3);
  wall.globalCompositeOperation = "source-over";
  wall.fillStyle = "#0d0d0c";
  wall.fillRect(0, 0, w, h);
  wall.globalCompositeOperation = "lighter";
  zonePositions(tv).forEach((point, i) => {
    if (!point || i * 3 >= colours.length) return;
    const g = wall.createRadialGradient(...point, 0, ...point, w * 0.17);
    g.addColorStop(0, css(zone(i), 0.5));
    g.addColorStop(0.4, css(zone(i), 0.17));
    g.addColorStop(1, css(zone(i), 0));
    wall.fillStyle = g;
    wall.fillRect(0, 0, w, h);
  });
  wall.globalCompositeOperation = "source-over";
  wall.fillStyle = "#000";
  wall.fillRect(tv.x - 5, tv.y - 5, tv.w + 10, tv.h + 10);
  if ($("signal").value !== "none") wall.drawImage(picture.canvas, tv.x, tv.y, tv.w, tv.h);

  const count = colours.length / 3;
  const step = strip.canvas.width / count;
  strip.fillStyle = "#0d0d0c";
  strip.fillRect(0, 0, strip.canvas.width, strip.canvas.height);
  for (let i = 0; i < count; i++) {
    strip.fillStyle = css(zone(i));
    strip.fillRect(i * step + 1, 2, step - 2, strip.canvas.height - 4);
  }
}

function step(milliseconds) {
  const now = milliseconds * 1000;
  drawPicture(milliseconds / 1000);
  if ($("signal").value !== "none") {
    const cells = readCells();
    if ($("signal").value === "HDR10") toHdr10(cells);
    if (box.push(cells, now, { damage: Math.random() * 100 < Number($("damage").value) }) < 0) refused++;
  }
  box.tick(now);
  drawRoom();
  const { signal, transfer, still } = box.info();
  $("state").textContent = `${signal ? `Picture read as ${transfer}${still ? ", frozen" : ""}` : "No signal"} · ${refused} damaged frames refused`;
  requestAnimationFrame(step);
}
requestAnimationFrame(step);
