#!/usr/bin/env node
// Bake pixelfx (https://github.com/patch-gg/pixelfx, MIT) effects into .pfx clips for qeaf_pixelfx_player.h.
//
//   node tools/pixelfx/bake.mjs --src <pixelfx checkout> [--out dir] [--fps n] [--c] [--actor] <ids...|all>
//
// ids: fire/torch, a category (fire), or "all". --c also writes a C header with the bytes.
import { writeFileSync, mkdirSync, existsSync } from "node:fs";
import { join, resolve, dirname } from "node:path";
import { pathToFileURL } from "node:url";

const args = process.argv.slice(2), ids = [];
let src = process.env.PIXELFX_DIR, out = "build/pixelfx", fps, asC = false, actor = false;
for (let i = 0; i < args.length; i++) {
  const a = args[i];
  if (a === "--src") src = args[++i];
  else if (a === "--out") out = args[++i];
  else if (a === "--fps") fps = Number(args[++i]);
  else if (a === "--c") asC = true;
  else if (a === "--actor") actor = true;
  else ids.push(a);
}
if (!src || !existsSync(join(src, "tools/lib/fxlib.mjs")) || !ids.length || (fps !== undefined && !(fps > 0 && fps <= 120))) {
  console.error("usage: bake.mjs --src <pixelfx checkout> [--out dir] [--fps 1..120] [--c] [--actor] <ids...|all>");
  process.exit(2);
}
const lib = await import(pathToFileURL(resolve(src, "tools/lib/fxlib.mjs")).href);
const core = await import(pathToFileURL(resolve(src, "src/core/index.js")).href);

// Keys: color = alpha * 65536 + rgb565 (0 = empty), light = rgb565 (0 = none).
const p565 = (c) => (((c & 255) >> 3) << 11) | ((((c >>> 8) & 255) >> 2) << 5) | (((c >>> 16) & 255) >> 3);
const colorKey = (c) => (c >>> 24 < 8 ? 0 : (c >>> 24) * 65536 + p565(c));
const lightKey = (c) => p565(c);
const channels = (k) => [((k >> 11) & 31) * 2, (k >> 5) & 63, (k & 31) * 2, Math.floor(k / 65536) / 4];

// Median cut over the clip's colors, weighted by how often each is used, down to 255 entries.
function palette(hist) {
  const all = [...hist].map(([k, n]) => ({ k, n, v: channels(k) }));
  const spread = (box) => {
    let best = 0, axis = 0;
    for (let a = 0; a < 4; a++) {
      let lo = Infinity, hi = -Infinity;
      for (const e of box) { lo = Math.min(lo, e.v[a]); hi = Math.max(hi, e.v[a]); }
      if (hi - lo > best) (best = hi - lo), (axis = a);
    }
    return { box, axis, range: best };
  };
  const boxes = all.length ? [spread(all)] : [];
  while (boxes.length < 255) {
    let pick = -1, score = 0;
    boxes.forEach((b, i) => {
      if (b.box.length < 2) return;
      const s = b.range * b.range * Math.sqrt(b.box.reduce((t, e) => t + e.n, 0));
      if (s > score) (score = s), (pick = i);
    });
    if (pick < 0) break;
    const { box, axis } = boxes[pick];
    box.sort((x, y) => x.v[axis] - y.v[axis]);
    const half = box.reduce((t, e) => t + e.n, 0) / 2;
    let cut = 0, seen = 0;
    while (cut < box.length - 1 && seen < half) seen += box[cut++].n;
    boxes.splice(pick, 1, spread(box.slice(0, cut)), spread(box.slice(cut)));
  }
  const pal = [], map = new Map([[0, 0]]);
  for (const { box } of boxes) {
    // the most used member stands for its box, so common colors stay exact
    const rep = box.reduce((a, e) => (e.n > a.n ? e : a));
    const j = pal.push(rep.k);
    for (const e of box) map.set(e.k, j);
  }
  return { pal, map };
}
function index(layers, key) {
  const hist = new Map();
  for (const buf of layers)
    for (let i = 0; i < buf.length; i++) {
      const k = key(buf[i]);
      if (k) hist.set(k, (hist.get(k) ?? 0) + 1);
    }
  const { pal, map } = palette(hist);
  const planes = layers.map((buf) => {
    const p = new Uint8Array(buf.length);
    for (let i = 0; i < buf.length; i++) p[i] = map.get(key(buf[i]));
    return p;
  });
  return { pal, planes };
}
// one layer of one frame: bbox (x, y, w, h as u16) then runs of [index][LEB128 length] inside the box
function plane(p, w, h, bytes) {
  let x0 = w, y0 = h, x1 = -1, y1 = -1;
  for (let y = 0; y < h; y++)
    for (let x = 0; x < w; x++)
      if (p[y * w + x]) { x0 = Math.min(x0, x); x1 = Math.max(x1, x); y0 = Math.min(y0, y); y1 = Math.max(y1, y); }
  const bw = x1 < 0 ? 0 : x1 - x0 + 1, bh = x1 < 0 ? 0 : y1 - y0 + 1;
  for (const v of [bw ? x0 : 0, bh ? y0 : 0, bw, bh]) bytes.push(v & 255, v >> 8);
  let last = -1, n = 0;
  const flush = () => {
    if (!n) return;
    bytes.push(last);
    for (; n > 127; n >>>= 7) bytes.push((n & 127) | 128);
    bytes.push(n);
    n = 0;
  };
  for (let y = 0; y < bh; y++)
    for (let x = 0; x < bw; x++) {
      const v = p[(y0 + y) * w + x0 + x];
      if (v !== last) { flush(); last = v; }
      n++;
    }
  flush();
}
function encode(fx) {
  const r = lib.renderFrames(fx, { bg: "none", fps });
  if (actor && fx.meta.actor) {
    // draw the stand-in character between the back and front layers, as the pixelfx gallery does
    const [W, H] = fx.meta.size, [OX, OY] = fx.meta.origin, f = core.createFrame(W, H);
    const inst = core.createFx(fx.mod, { x: OX, y: OY });
    for (let i = 0; i < r.n; i++) {
      if (i) inst.update(1 / r.fps);
      core.clearFrame(f);
      const t = fx.meta.loop ? inst.t % fx.meta.duration : Math.min(inst.t, fx.meta.duration);
      inst.draw(f, "back");
      core.drawActor(core.painterFor(f).place(OX, OY), inst.options.actor ?? core.stockActor(), core.actorAlphaOf(fx.mod, t, inst.options));
      inst.draw(f, "front");
      lib.edgeFade(f);
      r.frames[i].raw = f.color.slice();
      r.frames[i].light = f.light.slice();
    }
  }
  const col = index(r.frames.map((f) => f.raw), colorKey), lit = index(r.frames.map((f) => f.light), lightKey);
  const head = [...Buffer.from("PFX1")];
  const u16 = (a, v) => a.push(v & 255, (v >> 8) & 255);
  const u32 = (a, v) => a.push(v & 255, (v >>> 8) & 255, (v >>> 16) & 255, (v >>> 24) & 255);
  u16(head, r.w); u16(head, r.h); u16(head, fx.meta.origin[0]); u16(head, fx.meta.origin[1]);
  u16(head, Math.round(r.fps)); u16(head, r.n); head.push(fx.meta.loop ? 1 : 0, 0);
  u16(head, col.pal.length); u16(head, lit.pal.length);
  for (const k of col.pal) { u16(head, k % 65536); head.push(Math.floor(k / 65536)); }
  for (const k of lit.pal) u16(head, k);
  const body = [], offs = [], base = head.length + (r.n + 1) * 4;
  for (let i = 0; i < r.n; i++) {
    offs.push(base + body.length);
    plane(col.planes[i], r.w, r.h, body);
    plane(lit.planes[i], r.w, r.h, body);
  }
  offs.push(base + body.length);
  for (const o of offs) u32(head, o);
  const data = Buffer.alloc(head.length + body.length);
  data.set(head, 0);
  data.set(body, head.length);
  return { data, w: r.w, h: r.h, n: r.n, fps: r.fps };
}

const list = ids.includes("all") ? lib.allIds() : lib.resolveIds(ids);
if (!list.length) process.exit(1);
const index_ = [];
let failed = 0;
for (const id of list) {
  try {
    const fx = await lib.loadEffect(id), c = encode(fx);
    const file = join(out, id + ".pfx");
    mkdirSync(dirname(file), { recursive: true });
    writeFileSync(file, c.data);
    if (asC) {
      const sym = "pfx_" + id.replace(/[^a-z0-9]+/gi, "_");
      const rows = [];
      for (let i = 0; i < c.data.length; i += 16) rows.push("    " + [...c.data.subarray(i, i + 16)].join(",") + ",");
      writeFileSync(join(out, sym + ".h"),
        `/* Baked from pixelfx "${id}" (MIT, (c) 2026 Patch, Hugo Duprez). Generated: do not edit. */\n` +
        `#include <stdint.h>\nstatic const uint8_t ${sym}[${c.data.length}] = {\n${rows.join("\n")}\n};\n`);
    }
    index_.push({ id, bytes: c.data.length, width: c.w, height: c.h, frames: c.n, fps: c.fps, loop: fx.meta.loop });
  } catch (e) {
    failed++;
    console.error(`${id}: ${e.message}`);
  }
}
mkdirSync(out, { recursive: true });
writeFileSync(join(out, "index.json"), JSON.stringify(index_, null, 1));
const total = index_.reduce((s, e) => s + e.bytes, 0);
console.log(`${index_.length} clips, ${failed} failed, ${(total / 1048576).toFixed(1)} MiB -> ${out}`);
process.exit(failed ? 1 : 0);
