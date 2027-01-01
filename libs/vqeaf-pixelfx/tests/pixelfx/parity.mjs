// Reference scene drawn by the original pixelfx. Usage: node parity.mjs <pixelfx dir> <out.bin>
import { writeFileSync } from "node:fs";
import { resolve, join } from "node:path";
import { pathToFileURL } from "node:url";
const core = await import(pathToFileURL(resolve(join(process.argv[2], "src/core/index.js"))).href);
const { createFrame, painterFor, RAMP, at, fly, rand, noise2, fbm, Rng, bolt } = core;
const f = createFrame(96, 96), p = painterFor(f), C = RAMP.fire, I = RAMP.ice;
for (const [flip, ang] of [[false, 0], [true, 0.6]]) {
  p.reset().place(48, 48, flip, ang);
  p.circle(-20, -18, 11.5, C[4]);
  p.ellipse(18, -20, 14, 7, C[3], 0.6);
  p.ring(0, 0, 30, 4, I[5], 0.8);
  p.arc(0, 0, 40, 7, -1.2, 1.9, C[6]);
  p.line(-40, 30, 35, 12, I[6]);
  p.rect(-30, 12, 17, 9, C[2], 0.4);
  p.glow(10, 10, 26, C[5], 0.6);
  p.glowRing(0, 0, 30, 8, I[4], 0.4);
  for (let i = 0; i < 40; i++) {
    const [x, y] = fly(0, 0, rand(i, 1, 2) * 80 - 40, rand(i, 3, 4) * -60, 0.7, 90, 2);
    p.px(x, y, at(C, rand(i, 5, 6)));
    p.light(x, y, C[5], 0.5);
    p.blend(x + 3, y + 3, I[3], 0.5);
    p.dot(noise2(i * 0.37, 2.1, 7) * 30, fbm(i * 0.21, 0.4, 3) * 30 + 30, I[7], 0.7);
  }
  for (const [x, y] of bolt(new Rng(9), -40, -40, 40, 35, { depth: 4 })) p.px(x, y, C[7]);
}
writeFileSync(process.argv[3], Buffer.concat([Buffer.from(f.color.buffer), Buffer.from(f.light.buffer)]));
