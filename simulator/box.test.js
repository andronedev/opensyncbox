// Run with: node --test simulator
import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { Box, HEIGHT, WIDTH } from "./box.js";

const bytes = await readFile(new URL("opensyncbox.wasm", import.meta.url));

const paint = (colour) => {
  const cells = new Uint8Array(WIDTH * HEIGHT * 3);
  for (let i = 0; i < WIDTH * HEIGHT; i++) cells.set(colour(i % WIDTH, Math.floor(i / WIDTH)), i * 3);
  return cells;
};

function play(box, cells, frames, options) {
  let now = 0;
  let result;
  for (let i = 0; i < frames; i++) {
    result = box.push(cells, (now += 16667), options);
    box.tick(now);
  }
  return result;
}

test("the strip follows the sides of the picture", async () => {
  const box = await Box.load(bytes);
  const cells = paint((x, y) => (y < 3 ? [0, 255, 0] : x < WIDTH / 2 ? [255, 0, 0] : [0, 0, 255]));
  assert.equal(play(box, cells, 200), 1);
  const zone = (i) => [...box.colours().subarray(i * 3, i * 3 + 3)];
  assert.deepEqual([zone(0), zone(11), zone(23), zone(27)], [[0, 0, 255], [0, 255, 0], [255, 0, 0], [0, 0, 0]]);
  assert.deepEqual(box.info(), { signal: true, transfer: "SDR", live: false, still: true });
});

test("damaged frames are refused", async () => {
  const box = await Box.load(bytes);
  assert.equal(play(box, paint(() => [200, 200, 200]), 5, { damage: true }), -1);
  assert.equal(box.info().signal, false);
});

test("a plain colour needs no picture, and live colours take over for two seconds", async () => {
  const box = await Box.load(bytes);
  const wait = (from, to) => {
    for (let now = from; now <= to; now += 10_000) box.tick(now);
  };
  box.set("source", 1);
  box.set("colour", 0x00ff00);
  wait(0, 2_000_000);
  assert.deepEqual([...box.colours().subarray(0, 3)], [0, 255, 0]);
  assert.equal(box.live([[9, 8, 7]], 2_000_000), true);
  wait(2_000_000, 3_900_000);
  assert.deepEqual([...box.colours().subarray(0, 6)], [9, 8, 7, 0, 0, 0]);
  assert.equal(box.info().live, true);
  wait(3_900_000, 6_000_000);
  assert.deepEqual([...box.colours().subarray(0, 3)], [0, 255, 0]);
  assert.equal(box.live(Array(65).fill([1, 1, 1]), 6_000_000), false);
});

test("settings stay in range", async () => {
  const box = await Box.load(bytes);
  box.set("brightness", 900);
  assert.equal(box.get("brightness"), box.range("brightness")[1]);
});
