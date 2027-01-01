// Composite of the original effect over a solid background, as RGB565 frames.
// Usage: node player.mjs <pixelfx dir> <id> <out.bin>
import { writeFileSync } from "node:fs";
import { resolve, join } from "node:path";
import { pathToFileURL } from "node:url";
const [dir, id, out] = process.argv.slice(2);
const lib = await import(pathToFileURL(resolve(join(dir, "tools/lib/fxlib.mjs"))).href);
const core = await import(pathToFileURL(resolve(join(dir, "src/core/index.js"))).href);
const r = lib.renderFrames(await lib.loadEffect(id), { bg: "none" }), n = r.w * r.h;
const all = new Uint16Array(n * r.frames.length), rgba = new Uint8ClampedArray(n * 4);
r.frames.forEach((fr, i) => {
  core.composite({ w: r.w, h: r.h, color: fr.raw, light: fr.light }, rgba, core.rgb(24, 20, 32));
  for (let j = 0; j < n; j++) all[i * n + j] = ((rgba[j * 4] >> 3) << 11) | ((rgba[j * 4 + 1] >> 2) << 5) | (rgba[j * 4 + 2] >> 3);
});
writeFileSync(out, Buffer.from(all.buffer));
