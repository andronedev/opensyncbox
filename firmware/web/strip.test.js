// Run simulator/build.sh, then: node --test firmware/web
import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { runInNewContext } from "node:vm";
import { Box, HEIGHT, SETTINGS, WIDTH } from "../../simulator/box.js";

const read = (name) => readFile(new URL(name, import.meta.url), "utf8");
const page = runInNewContext(`${await read("strip.js")}; ({ SIDES, ORDERS, placeZones, planStrip, findOrder })`);
const words = runInNewContext(`${await read("words.js")}; WORDS`);
const wasm = await readFile(new URL("../../simulator/opensyncbox.wasm", import.meta.url));
const plain = (value) => JSON.parse(JSON.stringify(value));

test("the drawing agrees with the core", async () => {
  for (const startCorner of [0, 1, 2, 3]) {
    for (const clockwise of [0, 1]) {
      const settings = { left: 5, top: 12, right: 7, bottom: 6, startCorner, clockwise, skip: 1, stripZones: 40, startGap: 30, endGap: 50 };
      const box = await Box.load(wasm);
      for (const [name, value] of Object.entries({ ...settings, depth: 1, saturation: 100 })) box.set(name, value);
      // The level tells where a cell is along its side.
      const cells = new Uint8Array(WIDTH * HEIGHT * 3);
      for (let y = 0; y < HEIGHT; y++) {
        for (let x = 0; x < WIDTH; x++) {
          const level = (part) => 100 + 150 * part;
          const along = y === 0 ? x / WIDTH : y === HEIGHT - 1 ? 1 - x / WIDTH : x === 0 ? 1 - y / HEIGHT : y / HEIGHT;
          const colour = y === 0 ? [0, level(along), 0] : y === HEIGHT - 1 ? [level(along), level(along), 0] : x === 0 ? [level(along), 0, 0] : [0, 0, level(along)];
          cells.set(colour, (y * WIDTH + x) * 3);
        }
      }
      for (let now = 1; now < 3e6; now += 16667) {
        box.push(cells, now, { hdr: 0 });
        box.tick(now);
      }
      const colours = box.colours();
      const zones = page.placeZones(settings);
      assert.equal(zones.length, 30);
      for (const { at, side, from, to } of zones) {
        const [red, green, blue] = colours.subarray(at * 3, at * 3 + 3);
        const main = Math.max(red, green, blue) / 2;
        const seen = red > main && green > main ? 3 : [red, green, blue].findIndex((level) => level > main);
        const label = `corner ${startCorner}, clockwise ${clockwise}, zone ${at}`;
        // The corner cells belong to two sides.
        if (from > 0.05 && to < 0.95) {
          assert.equal(seen, side, label);
          const level = 255 * ((100 + (150 * (from + to)) / 2) / 255) ** 2.2 / 255;
          assert.ok(Math.abs(Math.max(red, green, blue) / 255 - level) < 0.12, label);
        }
      }
    }
  }
});

test("a strip on three sides that stops above the bottom", () => {
  const plan = page.planStrip({ corner: 3, clockwise: false, skip: 0, marks: [4, 16, 21] });
  assert.deepEqual(plain(plan), { startCorner: 3, clockwise: 0, skip: 0, left: 5, top: 12, right: 5, bottom: 0, startGap: 26, endGap: 26 });
});

test("a strip all around, too short for the bottom", () => {
  const plan = page.planStrip({ corner: 0, clockwise: true, skip: 2, marks: [10, 26, 35, 41] });
  assert.deepEqual([plan.left, plan.top, plan.right, plan.bottom, plan.startGap, plan.endGap], [9, 16, 9, 6, 0, 63]);
});

test("two answers are enough to find the colour order", () => {
  for (const current of page.ORDERS.keys()) {
    page.ORDERS.forEach((real, expected) => {
      const see = (asked) => "RGB".indexOf(real[page.ORDERS[current].indexOf(asked)]);
      assert.equal(page.findOrder(current, see("R"), see("G")), expected);
    });
  }
});

test("both languages say the same things, and the page uses only its own numbers", async () => {
  assert.deepEqual(Object.keys(words.fr), Object.keys(words.en));
  const [app, html, style] = await Promise.all(["app.js", "index.html", "style.css"].map(read));
  const ids = runInNewContext(`[${app.match(/const IDS = \[([^\]]*)\]/)[1]}]`);
  assert.deepEqual(plain(ids), Object.keys(SETTINGS));
  for (const [, key] of html.matchAll(/data-t(?:-label)?="(\w+)"/g)) assert.equal(typeof words.fr[key], "string", key);
  // Links are only followed on a click, and do not tell where they come from.
  const loaded = html.replaceAll(/<a href="[^"]+" target="_blank" rel="noreferrer">/g, "");
  const addresses = (loaded + app + style).match(/https?:\/\/[^"')\s]+/g);
  assert.deepEqual(addresses, ["http://www.w3.org/2000/svg"], "a name, not an address the browser opens");
});
