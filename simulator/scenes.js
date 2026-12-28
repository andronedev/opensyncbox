// Moving test pictures, drawn on a 16:9 canvas. `t` is in seconds.

const fill = (c, colour, x, y, w, h) => {
  c.fillStyle = colour;
  c.fillRect(x, y, w, h);
};

const glow = (c, x, y, radius, colour) => {
  const g = c.createRadialGradient(x, y, 0, x, y, radius);
  g.addColorStop(0, colour);
  g.addColorStop(1, `${colour}00`);
  fill(c, g, 0, 0, c.canvas.width, c.canvas.height);
};

export const SCENES = {
  Sunset(c, w, h, t) {
    const sky = c.createLinearGradient(0, 0, 0, h);
    sky.addColorStop(0, "#24386b");
    sky.addColorStop(0.55, "#d9653b");
    sky.addColorStop(0.7, "#f2b05e");
    fill(c, sky, 0, 0, w, h);
    glow(c, w * (0.5 + 0.35 * Math.sin(t / 4)), h * 0.62, h * 0.5, "#fff0c0");
    fill(c, "#12222e", 0, h * 0.72, w, h);
  },
  Forest(c, w, h, t) {
    fill(c, "#0e2a18", 0, 0, w, h);
    for (let i = 0; i < 7; i++) {
      glow(c, w * (0.5 + 0.55 * Math.sin(t / 3 + i * 1.7)), h * (0.5 + 0.5 * Math.cos(t / 5 + i)), h * 0.45, i % 2 ? "#4f9a3a" : "#a8c04a");
    }
  },
  "Dark room": (c, w, h, t) => {
    fill(c, "#0a0b10", 0, 0, w, h);
    glow(c, w * 0.12, h * 0.4, h * (0.5 + 0.03 * Math.sin(t * 7)), "#5a3313");
    glow(c, w * 0.9, h * 0.2, h * 0.5, "#12213d");
  },
  "Fast cuts": (c, w, h, t) => {
    const shots = [["#d8e6f5", "#4d7fb8"], ["#101018", "#7a1d1d"], ["#f1d9a0", "#577a3a"], ["#1d1233", "#c03a8a"]];
    const [a, b] = shots[Math.floor(t / 1.5) % shots.length];
    const g = c.createLinearGradient(0, 0, w, h);
    g.addColorStop(0, a);
    g.addColorStop(1, b);
    fill(c, g, 0, 0, w, h);
  },
  "Side check": (c, w, h) => {
    fill(c, "#202020", 0, 0, w, h);
    fill(c, "#ff0000", 0, 0, w * 0.2, h);
    fill(c, "#0000ff", w * 0.8, 0, w * 0.2, h);
    fill(c, "#ffffff", 0, h * 0.85, w, h);
    fill(c, "#00ff00", 0, 0, w, h * 0.15);
  },
};
