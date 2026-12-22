//! sfx.rs - `no_std` Rust reference for `qeaf_sfx.h`.
//!
//! Game sound-effect synthesis ported from Kawaiiak's `sfxEngine.ts`:
//! square / saw / triangle / sine / seeded-noise oscillators, frequency glide,
//! attack-hold-release envelope, a one-pole filter, DC blocker, soft limiter,
//! layered mixing, normalization, eight presets and PCM16 WAV output.
//!
//! Integer-only, no allocation. The C header is the primary implementation;
//! this mirror keeps Rust QEAPPs (such as the dungeon sample) able to use the
//! same `.vqe` library.

pub const RATE: i32 = 16000;
pub const MAX_LAYERS: usize = 4;

pub const OSC_SQUARE: u8 = 0;
pub const OSC_SAW: u8 = 1;
pub const OSC_TRI: u8 = 2;
pub const OSC_SINE: u8 = 3;
pub const OSC_NOISE: u8 = 4;

pub const FILTER_NONE: u8 = 0;
pub const FILTER_LOW: u8 = 1;
pub const FILTER_HIGH: u8 = 2;
pub const FILTER_BAND: u8 = 3;

pub const PRESET_COUNT: i32 = 8;

#[derive(Clone, Copy)]
pub struct Layer {
    pub osc: u8,
    pub filter: u8,
    pub freq_start: u16,
    pub freq_end: u16,
    pub glide_ms: u16,
    pub attack_ms: u16,
    pub hold_ms: u16,
    pub release_ms: u16,
    pub level: u16,
    pub cutoff: u16,
    pub delay_ms: u16,
    pub seed: u32,
}

pub const LAYER_NONE: Layer = Layer {
    osc: 0,
    filter: 0,
    freq_start: 0,
    freq_end: 0,
    glide_ms: 0,
    attack_ms: 0,
    hold_ms: 0,
    release_ms: 0,
    level: 0,
    cutoff: 0,
    delay_ms: 0,
    seed: 0,
};

#[derive(Clone, Copy)]
pub struct Spec {
    pub layers: [Layer; MAX_LAYERS],
    pub count: i32,
    pub length_ms: u16,
    pub normalize: u8,
    pub peak: u16,
}

#[derive(Clone, Copy)]
struct State {
    phase: u32,
    freq_q16: i32,
    freq_step: i32,
    freq_target: i32,
    env: i32,
    attack_left: i32,
    hold_left: i32,
    release_left: i32,
    attack_step: i32,
    release_decay: i32,
    lowpass: i32,
    dc_x1: i32,
    dc_y1: i32,
    rng: u32,
}

fn clamp(value: i32, low: i32, high: i32) -> i32 {
    if value < low { low } else if value > high { high } else { value }
}

fn mul(a: i32, b: i32) -> i32 {
    (((a as i64) * (b as i64)) >> 16) as i32
}

pub fn sine(phase: u32) -> i32 {
    let half = phase & 32767;
    let u = half >> 7;
    let s = (4 * u * (256 - u) / 256) as i32 * 256;
    if phase & 32768 != 0 { -s } else { s }
}

pub fn rand(state: &mut u32) -> u32 {
    let x = state.wrapping_add(0x6D2B_79F5);
    let mut t = x;
    t = (t ^ (t >> 15)).wrapping_mul(t | 1);
    t ^= t.wrapping_add((t ^ (t >> 7)).wrapping_mul(t | 61));
    *state = x;
    t ^ (t >> 14)
}

pub fn noise(state: &mut u32) -> i32 {
    ((rand(state) >> 16) as i32) - 32768
}

pub fn osc(kind: u8, phase: u32, rng: &mut u32) -> i32 {
    match kind {
        OSC_SAW => (phase as i32) * 2 - 65536,
        OSC_TRI => {
            if phase < 32768 {
                (phase as i32) * 4 - 65536
            } else {
                196608 - (phase as i32) * 4
            }
        }
        OSC_SINE => sine(phase),
        OSC_NOISE => noise(rng) * 2,
        _ => if phase < 32768 { 65536 } else { -65536 },
    }
}

pub fn cutoff_q16(cutoff: u16) -> i32 {
    let fc = if cutoff < 1 { 1 } else { cutoff as i32 };
    clamp(((fc as i64) * 65536 / ((fc + 2560) as i64)) as i32, 64, 65536)
}

fn soft_clip(value: i32) -> i32 {
    const KNEE: i32 = 28000;
    if value > KNEE {
        KNEE + (32767 - KNEE) * (value - KNEE) /
               (value - KNEE + (32767 - KNEE))
    } else if value < -KNEE {
        -KNEE - (32767 - KNEE) * (-value - KNEE) /
                (-value - KNEE + (32767 - KNEE))
    } else {
        value
    }
}

impl State {
    fn new(layer: &Layer) -> State {
        let attack = ((layer.attack_ms as i32) * RATE / 1000).max(1);
        let hold = ((layer.hold_ms as i32) * RATE / 1000).max(0);
        let release = ((layer.release_ms as i32) * RATE / 1000).max(1);
        let freq_q16 = (layer.freq_start as i32) << 16;
        let freq_target =
            (if layer.freq_end != 0 { layer.freq_end } else { layer.freq_start } as i32) << 16;
        let glide = (layer.glide_ms as i32) * RATE / 1000;
        State {
            phase: 0,
            freq_q16,
            freq_step: if glide > 0 { (freq_target - freq_q16) / glide } else { 0 },
            freq_target,
            env: 0,
            attack_left: attack,
            hold_left: hold,
            release_left: release,
            attack_step: 65536 / attack,
            release_decay: clamp(5 * 65536 / release, 1, 65535),
            lowpass: 0,
            dc_x1: 0,
            dc_y1: 0,
            rng: if layer.seed != 0 { layer.seed } else { 0x9E37_79B9 },
        }
    }

    fn sample(&mut self, layer: &Layer) -> i32 {
        if self.attack_left > 0 {
            self.env += self.attack_step;
            if self.env > 65536 { self.env = 65536; }
            self.attack_left -= 1;
        } else if self.hold_left > 0 {
            self.env = 65536;
            self.hold_left -= 1;
        } else if self.release_left > 0 {
            self.env -= (((self.env as i64) * (self.release_decay as i64)) >> 16) as i32;
            if self.env < 0 { self.env = 0; }
            self.release_left -= 1;
        } else {
            self.env = 0;
        }

        if self.freq_step != 0 {
            self.freq_q16 += self.freq_step;
            if (self.freq_step > 0 && self.freq_q16 > self.freq_target) ||
               (self.freq_step < 0 && self.freq_q16 < self.freq_target) {
                self.freq_q16 = self.freq_target;
            }
            if self.freq_q16 < 0 { self.freq_q16 = 0; }
        }

        let phase = self.phase;
        self.phase = (self.phase + (self.freq_q16 / RATE) as u32) & 0xFFFF;
        let mut value = osc(layer.osc, phase, &mut self.rng);

        if layer.filter != FILTER_NONE {
            let coefficient = cutoff_q16(layer.cutoff);
            self.lowpass += ((((value - self.lowpass) as i64) *
                              (coefficient as i64)) >> 16) as i32;
            value = if layer.filter == FILTER_LOW {
                self.lowpass
            } else if layer.filter == FILTER_HIGH {
                value - self.lowpass
            } else {
                self.lowpass - (value - self.lowpass)
            };
        }

        let dc = value - self.dc_x1 +
                 ((((self.dc_y1 as i64) * 65208) >> 16) as i32);
        self.dc_x1 = value;
        self.dc_y1 = dc;

        mul(mul(dc, self.env), (layer.level as i32) << 8)
    }
}

/// Renders into `out`, using `mix` as int32 scratch. Returns the sample count.
pub fn render(spec: &Spec, out: &mut [i16], mix: &mut [i32]) -> usize {
    let wanted = (RATE * spec.length_ms as i32 / 1000).max(0) as usize;
    let total = wanted.min(out.len()).min(mix.len());
    for sample in mix.iter_mut().take(total) { *sample = 0; }

    let count = clamp(spec.count, 0, MAX_LAYERS as i32) as usize;
    for layer_index in 0..count {
        let layer = &spec.layers[layer_index];
        let mut state = State::new(layer);
        let delay = (layer.delay_ms as i32 * RATE / 1000).max(0) as usize;
        for i in delay..total {
            mix[i] = mix[i].wrapping_add(state.sample(layer));
        }
    }

    let mut peak = 0i64;
    for &sample in mix.iter().take(total) {
        let magnitude = if sample < 0 { -(sample as i64) } else { sample as i64 };
        if magnitude > peak { peak = magnitude; }
    }
    let gain = if spec.normalize != 0 && peak > 0 {
        (((spec.peak as i64) << 16) / peak) as i32
    } else {
        65536
    };
    for i in 0..total {
        let value = soft_clip(mul(mix[i], gain));
        out[i] = clamp(value, -32768, 32767) as i16;
    }
    total
}

fn layer(osc_kind: u8, start: u16, end: u16, glide: u16, attack: u16,
         hold: u16, release: u16, level: u16) -> Layer {
    Layer {
        osc: osc_kind,
        filter: FILTER_NONE,
        freq_start: start,
        freq_end: end,
        glide_ms: glide,
        attack_ms: attack,
        hold_ms: hold,
        release_ms: release,
        level,
        cutoff: 0,
        delay_ms: 0,
        seed: 0x9E37_79B9,
    }
}

fn spec(length_ms: u16, normalize: bool, peak: u16) -> Spec {
    Spec {
        layers: [LAYER_NONE; MAX_LAYERS],
        count: 0,
        length_ms,
        normalize: if normalize { 1 } else { 0 },
        peak,
    }
}

pub fn click() -> Spec {
    let mut s = spec(30, true, 22000);
    s.layers[0] = layer(OSC_SQUARE, 2000, 1200, 8, 1, 3, 18, 220);
    s.count = 1;
    s
}

pub fn coin() -> Spec {
    let mut s = spec(140, true, 24000);
    s.layers[0] = layer(OSC_SQUARE, 988, 1319, 50, 1, 15, 70, 220);
    s.count = 1;
    s
}

pub fn jump() -> Spec {
    let mut s = spec(160, true, 24000);
    s.layers[0] = layer(OSC_SQUARE, 300, 760, 120, 1, 20, 90, 220);
    s.count = 1;
    s
}

pub fn laser() -> Spec {
    let mut s = spec(220, true, 22000);
    s.layers[0] = layer(OSC_SAW, 1400, 160, 180, 1, 5, 180, 220);
    s.layers[0].filter = FILTER_HIGH;
    s.layers[0].cutoff = 1200;
    s.count = 1;
    s
}

pub fn explosion() -> Spec {
    let mut s = spec(400, true, 26000);
    s.layers[0] = layer(OSC_NOISE, 1, 1, 0, 1, 30, 320, 240);
    s.layers[0].filter = FILTER_LOW;
    s.layers[0].cutoff = 900;
    s.layers[0].seed = 0x51ED_270B;
    s.count = 1;
    s
}

pub fn hit() -> Spec {
    let mut s = spec(140, true, 25000);
    s.layers[0] = layer(OSC_NOISE, 1, 1, 0, 1, 10, 90, 200);
    s.layers[0].filter = FILTER_LOW;
    s.layers[0].cutoff = 1400;
    s.layers[1] = layer(OSC_SQUARE, 220, 120, 60, 1, 5, 60, 180);
    s.count = 2;
    s
}

pub fn powerup() -> Spec {
    let mut s = spec(300, true, 25000);
    s.layers[0] = layer(OSC_TRI, 523, 523, 0, 1, 20, 80, 180);
    s.layers[1] = layer(OSC_TRI, 659, 659, 0, 1, 20, 80, 180);
    s.layers[2] = layer(OSC_TRI, 784, 784, 0, 1, 20, 80, 180);
    s.layers[1].delay_ms = 70;
    s.layers[2].delay_ms = 140;
    s.count = 3;
    s
}

pub fn chime() -> Spec {
    let mut s = spec(420, true, 22000);
    s.layers[0] = layer(OSC_SINE, 880, 880, 0, 2, 60, 300, 180);
    s.layers[1] = layer(OSC_TRI, 1320, 1320, 0, 2, 40, 260, 120);
    s.count = 2;
    s
}

pub fn preset(index: i32) -> Spec {
    match index {
        1 => coin(),
        2 => jump(),
        3 => laser(),
        4 => explosion(),
        5 => hit(),
        6 => powerup(),
        7 => chime(),
        _ => click(),
    }
}

pub fn preset_name(index: i32) -> &'static str {
    match index {
        0 => "click",
        1 => "coin",
        2 => "jump",
        3 => "laser",
        4 => "explosion",
        5 => "hit",
        6 => "powerup",
        7 => "chime",
        _ => "unknown",
    }
}

fn le16(out: &mut [u8], at: usize, value: u16) {
    if let Some(slot) = out.get_mut(at) { *slot = (value & 0xFF) as u8; }
    if let Some(slot) = out.get_mut(at + 1) { *slot = (value >> 8) as u8; }
}

fn le32(out: &mut [u8], at: usize, value: u32) {
    le16(out, at, (value & 0xFFFF) as u16);
    le16(out, at + 2, (value >> 16) as u16);
}

/// PCM16 mono 16 kHz WAV. Returns the byte count, or None when the buffer is
/// too small.
pub fn wav(pcm: &[i16], out: &mut [u8]) -> Option<usize> {
    let data = pcm.len() * 2;
    let total = 44 + data;
    if out.len() < total { return None; }
    le32(out, 0, 0x4646_4952);
    le32(out, 4, (36 + data) as u32);
    le32(out, 8, 0x4556_4157);
    le32(out, 12, 0x2074_6D66);
    le32(out, 16, 16);
    le16(out, 20, 1);
    le16(out, 22, 1);
    le32(out, 24, RATE as u32);
    le32(out, 28, RATE as u32 * 2);
    le16(out, 32, 2);
    le16(out, 34, 16);
    le32(out, 36, 0x6174_6164);
    le32(out, 40, data as u32);
    for (i, &sample) in pcm.iter().enumerate() {
        le16(out, 44 + i * 2, sample as u16);
    }
    Some(total)
}
