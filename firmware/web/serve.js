// The page on a computer, in front of a make-believe box that runs the real core. Run simulator/build.sh, then:
//   node firmware/web/serve.js [port]
import { readFile } from "node:fs/promises";
import { createServer } from "node:http";
import { Box, HEIGHT, SETTINGS, WIDTH } from "../../simulator/box.js";

const TYPES = { html: "text/html", css: "text/css", js: "text/javascript" };
const box = await Box.load(await readFile(new URL("../../simulator/opensyncbox.wasm", import.meta.url)));
const names = Object.keys(SETTINGS);
const cells = new Uint8Array(WIDTH * HEIGHT * 3);
const now = () => Math.round(performance.now() * 1000);

setInterval(() => {
  const t = now() / 1e6;
  for (let i = 0; i < WIDTH * HEIGHT; i++) {
    const x = (i % WIDTH) / WIDTH;
    const y = Math.floor(i / WIDTH) / HEIGHT;
    const sun = Math.exp(-14 * ((x - 0.5 - 0.4 * Math.sin(t / 5)) ** 2 + (y - 0.35) ** 2));
    cells.set([60 + 150 * y + 180 * sun, 50 + 60 * y + 120 * sun, 170 - 120 * y].map((v) => Math.min(v, 255)), i * 3);
  }
  box.push(cells, now(), { hdr: 0 });
  box.tick(now());
}, 16);

const live = () => ({
  signal: Number(box.info().signal), live: Number(box.info().live), hdr: 1, width: 3840, height: 2160, rate: 60, rejected: 0,
  settings: names.map((name) => box.get(name)),
  strip: Buffer.from(box.colours()).toString("hex"),
});

createServer(async (request, response) => {
  const { pathname, searchParams } = new URL(request.url, "http://box");
  const number = (name) => Number(searchParams.get(name));
  if (request.method === "POST") {
    if (pathname === "/set") box.set(names[number("id")], number("value"));
    if (pathname === "/test") box.test(number("first"), number("count"), parseInt(searchParams.get("colour"), 16), now());
    return response.writeHead(204).end();
  }
  if (pathname === "/live") return response.end(JSON.stringify(live()));
  const file = pathname === "/" ? "index.html" : pathname.slice(1);
  if (!/^[a-z]+\.(html|css|js)$/.test(file)) return response.writeHead(404).end();
  const content = await readFile(new URL(file, import.meta.url)).catch(() => null);
  response.writeHead(content ? 200 : 404, { "Content-Type": TYPES[file.split(".")[1]] }).end(content);
}).listen(Number(process.argv[2] ?? 8090), "127.0.0.1");
