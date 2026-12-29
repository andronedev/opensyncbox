// The Rust core of the box, compiled to WebAssembly, behind the same frames the ESP32 sends.

export const WIDTH = 48;
export const HEIGHT = 27;
const CELLS = WIDTH * HEIGHT * 3;
const HEADER = 16;
const STATUS = 512;
const FRAME = HEADER + CELLS + STATUS;

export const SETTINGS = {
  left: 0, top: 1, right: 2, bottom: 3, startCorner: 4, clockwise: 5, skip: 6, stripZones: 7, colourOrder: 8,
  mode: 9, hdr: 10, brightness: 11, saturation: 12, depth: 13, red: 14, green: 15, blue: 16, letterbox: 17,
  smoothing: 18, enabled: 19, startGap: 20, endGap: 21, source: 22, colour: 23,
};

export const HDR_UNKNOWN = 255;

export class Box {
  static async load(bytes) {
    const { instance } = await WebAssembly.instantiate(bytes);
    return new Box(instance.exports);
  }

  constructor(core) {
    this.core = core;
    // One page of our own, out of reach of the core's stack and data.
    this.page = core.memory.grow(1) * 65536;
    this.scratch = this.page + FRAME;
    this.engine = core.osb_start();
  }

  bytes(at, length) {
    return new Uint8Array(this.core.memory.buffer, at, length);
  }

  view(at, length) {
    return new DataView(this.core.memory.buffer, at, length);
  }

  get(name) {
    return this.core.osb_get(this.engine, SETTINGS[name]);
  }

  set(name, value) {
    this.core.osb_set(this.engine, SETTINGS[name], value);
  }

  range(name) {
    this.core.osb_range(SETTINGS[name], this.scratch, this.scratch + 4);
    const view = this.view(this.scratch, 8);
    return [view.getInt32(0, true), view.getInt32(4, true)];
  }

  /** Sends one picture. `damage` flips a byte after the checksum, as a bad connection would. */
  push(cells, now, { hdr = HDR_UNKNOWN, damage = false } = {}) {
    const frame = this.bytes(this.page, FRAME);
    frame.fill(0);
    const sum = cells.reduce((total, cell) => (total + cell) & 0xffff, 0);
    frame.set([0x53, 0x42, 0x47, 0x32, WIDTH, HEIGHT, ~WIDTH & 255, ~HEIGHT & 255, 0, sum & 255, sum >> 8, 1]);
    frame.set([0x5a, 0xa5, 0xc3, 0x3c], 12);
    frame.set(cells, HEADER);
    const status = frame.subarray(HEADER + CELLS);
    status.set([0x53, 0x42, 0x58, 0x31, 3, hdr, 0x00, 0x0f, 0x70, 0x08, 60]);
    const crc = crc16(status.subarray(0, STATUS - 2));
    status.set([crc >> 8, crc & 255], STATUS - 2);
    if (damage) frame[HEADER + 40] ^= 0x20;
    return this.core.osb_push(this.engine, this.page, FRAME, now >>> 0);
  }

  tick(now) {
    this.core.osb_tick(this.engine, now >>> 0);
  }

  /** Lights a few zones in a plain colour (0xRRGGBB) and nothing else. */
  test(first, count, colour, now) {
    this.core.osb_test(this.engine, first, count, colour, now >>> 0);
  }

  /** Shows colours from the network, as [r, g, b] for each zone. */
  live(colours, now) {
    const rgb = colours.flat();
    this.bytes(this.scratch, 10 + rgb.length).set([0x41, 0, 0x0b, 1, 0, 0, 0, 0, rgb.length >> 8, rgb.length & 255, ...rgb]);
    return this.core.osb_ddp(this.engine, this.scratch, 10 + rgb.length, now >>> 0) === 1;
  }

  /** R, G and B of every zone, as sent to the strip. */
  colours() {
    const at = this.core.osb_colours(this.engine, this.scratch);
    return this.bytes(at, this.view(this.scratch, 4).getUint32(0, true) * 3);
  }

  info() {
    this.core.osb_info(this.engine, this.scratch);
    const view = this.view(this.scratch, 12);
    return {
      signal: view.getUint8(0) === 1,
      transfer: ["SDR", "HDR10", "HLG"][view.getUint8(1)],
      live: view.getUint8(10) === 1,
      still: view.getUint8(11) === 1,
    };
  }
}

function crc16(data) {
  let crc = 0xffff;
  for (const byte of data) {
    crc ^= byte << 8;
    for (let bit = 0; bit < 8; bit++) crc = crc & 0x8000 ? ((crc << 1) ^ 0x1021) & 0xffff : (crc << 1) & 0xffff;
  }
  return crc;
}
