/**
 * Generates the Robo app icon set from code so the brand stays reproducible.
 * Run with: pnpm --dir apps/mobile assets:generate
 *
 * The mark is a friendly robot head: an accent frame, dark face plate,
 * two eyes, a smile, and an antenna.
 */
import { mkdir, writeFile } from "node:fs/promises";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { createCanvas } from "@napi-rs/canvas";

const root = join(dirname(fileURLToPath(import.meta.url)), "..");
const assets = join(root, "assets");

const ACCENT = "#7CE3B1";
const ACCENT_DEEP = "#37C98B";
const INK = "#07111F";
const FACE = "#0B1A2B";

function roundedRect(ctx, x, y, width, height, radius) {
  ctx.beginPath();
  ctx.roundRect(x, y, width, height, radius);
}

/**
 * Draws the robot mark centered in a `size` box. `scale` controls how much of
 * the box the mark fills (1 = full 1024 design).
 */
function drawMark(ctx, size, { scale = 1, frame = ACCENT, face = FACE, mono = false } = {}) {
  const unit = (size / 1024) * scale;
  const cx = size / 2;
  const cy = size / 2;

  // Antenna
  ctx.strokeStyle = frame;
  ctx.lineWidth = 20 * unit;
  ctx.lineCap = "round";
  ctx.beginPath();
  ctx.moveTo(cx, cy - 220 * unit);
  ctx.lineTo(cx, cy - 282 * unit);
  ctx.stroke();

  ctx.fillStyle = frame;
  ctx.beginPath();
  ctx.arc(cx, cy - 306 * unit, 26 * unit, 0, Math.PI * 2);
  ctx.fill();

  // Head frame
  ctx.fillStyle = frame;
  roundedRect(ctx, cx - 240 * unit, cy - 220 * unit, 480 * unit, 400 * unit, 150 * unit);
  ctx.fill();

  // Face plate
  ctx.fillStyle = mono ? "rgba(0,0,0,0)" : face;
  if (mono) {
    ctx.globalCompositeOperation = "destination-out";
  }
  roundedRect(ctx, cx - 200 * unit, cy - 180 * unit, 400 * unit, 320 * unit, 110 * unit);
  ctx.fill();

  // Eyes
  ctx.fillStyle = frame;
  if (mono) {
    ctx.globalCompositeOperation = "source-over";
  }
  ctx.beginPath();
  ctx.arc(cx - 78 * unit, cy - 40 * unit, 40 * unit, 0, Math.PI * 2);
  ctx.arc(cx + 78 * unit, cy - 40 * unit, 40 * unit, 0, Math.PI * 2);
  ctx.fill();

  // Smile
  ctx.beginPath();
  ctx.arc(cx, cy + 58 * unit, 58 * unit, 0.16 * Math.PI, 0.84 * Math.PI);
  ctx.lineWidth = 20 * unit;
  ctx.lineCap = "round";
  ctx.strokeStyle = frame;
  ctx.stroke();

  if (mono) {
    ctx.globalCompositeOperation = "source-over";
  }
}

function iconCanvas(size) {
  const canvas = createCanvas(size, size);
  const ctx = canvas.getContext("2d");

  const background = ctx.createLinearGradient(0, 0, size, size);
  background.addColorStop(0, "#0E2036");
  background.addColorStop(1, INK);
  ctx.fillStyle = background;
  ctx.fillRect(0, 0, size, size);

  const glow = ctx.createRadialGradient(
    size * 0.5,
    size * 0.42,
    0,
    size * 0.5,
    size * 0.42,
    size * 0.46
  );
  glow.addColorStop(0, "rgba(124,227,177,0.16)");
  glow.addColorStop(1, "rgba(124,227,177,0)");
  ctx.fillStyle = glow;
  ctx.fillRect(0, 0, size, size);

  drawMark(ctx, size);

  return canvas;
}

function transparentCanvas(size, scale) {
  const canvas = createCanvas(size, size);
  const ctx = canvas.getContext("2d");
  drawMark(ctx, size, { scale });
  return canvas;
}

async function save(canvas, name) {
  await writeFile(join(assets, name), await canvas.encode("png"));
  console.log(`wrote assets/${name} (${canvas.width}x${canvas.height})`);
}

await mkdir(assets, { recursive: true });

await save(iconCanvas(1024), "icon.png");
await save(transparentCanvas(1024, 0.62), "adaptive-icon.png");
await save(transparentCanvas(512, 0.82), "splash-icon.png");
await save(iconCanvas(48), "favicon.png");
await save(transparentCanvas(96, 0.86), "notification-icon.png");

console.log(`Palette: ${ACCENT} / ${ACCENT_DEEP} / ${INK}`);
