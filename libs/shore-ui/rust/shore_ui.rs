//! shore_ui.rs - `no_std` reference for `qeaf_shore.h`, the portable model
//! core ported from ShoreUI (terry65536/ShoreUI, MIT).
//!
//! Mirrors the C header: tide, timeline, sensor feed, light dimmer, keypad,
//! responsive layout policy and the RGB565 palette. Drawing stays in the app.

pub const BAYS: usize = 3;
pub const MAX_SAMPLES: usize = 97;
pub const FEED_MAX: usize = 96;
pub const KEYPAD_MAX: usize = 15;

pub fn sin(turn: i32) -> i32 {
    let turn = turn & 1023;
    let half = turn & 511;
    let u = half / 2;
    let s = 4 * u * (256 - u) / 256;
    if turn & 512 != 0 { -s } else { s }
}

// ---- tide ---------------------------------------------------------------
#[allow(dead_code)]
#[derive(Clone, Copy)]
pub struct Tide {
    pub bay: i32,
    pub minute: i32,
    pub level: i32,
    pub next_minute: i32,
    pub next_high: i32,
}

pub fn tide_phase(bay: i32) -> i32 {
    let bay = bay.clamp(0, BAYS as i32 - 1);
    (bay * 170) & 1023
}

pub fn tide_level(bay: i32, minute: i32) -> i32 {
    let mut m = minute % 1440;
    if m < 0 { m += 1440; }
    let turn = (m * 2048 / 1440 + tide_phase(bay)) & 1023;
    (500 + sin(turn) * 380 / 256).clamp(0, 1000)
}

pub fn tide(bay: i32, minute: i32) -> Tide {
    let mut m = minute % 1440;
    if m < 0 { m += 1440; }
    let turn = (m * 2048 / 1440 + tide_phase(bay)) & 1023;
    let to_high = (256 - turn) & 1023;
    let to_low = (768 - turn) & 1023;
    let next_high = if to_high < to_low { 1 } else { 0 };
    let delta = if next_high == 1 { to_high } else { to_low };
    let mut next_minute = delta * 1440 / 2048;
    if next_minute == 0 { next_minute = 1; }
    Tide { bay, minute: m, level: tide_level(bay, m), next_minute, next_high }
}

// ---- timeline -----------------------------------------------------------
#[derive(Clone, Copy)]
pub struct Timeline {
    pub count: i32,
    pub normalized: [u16; MAX_SAMPLES],
    pub raw_min: u16,
    pub raw_max: u16,
    pub cursor: i32,
}

impl Timeline {
    pub fn new() -> Self {
        Timeline { count: 0, normalized: [0; MAX_SAMPLES], raw_min: 0, raw_max: 0, cursor: 0 }
    }

    pub fn init(&mut self, samples: &[u16]) -> i32 {
        let count = samples.len();
        if count < 2 || count > MAX_SAMPLES { return -1; }
        let mut low = samples[0];
        let mut high = samples[0];
        for &sample in &samples[1..] {
            if sample < low { low = sample; }
            if sample > high { high = sample; }
        }
        let mut span = high as i32 - low as i32;
        if span == 0 { span = 1; }
        self.count = count as i32;
        self.raw_min = low;
        self.raw_max = high;
        self.cursor = 1000;
        for (i, &sample) in samples.iter().enumerate() {
            self.normalized[i] = ((sample as i32 - low as i32) * 1000 / span) as u16;
        }
        0
    }

    pub fn index(&self) -> i32 {
        if self.count < 2 { return 0; }
        let index = (self.cursor * (self.count - 1) + 500) / 1000;
        index.clamp(0, self.count - 1)
    }

    pub fn value(&self) -> i32 {
        if self.count < 2 { return 0; }
        self.normalized[self.index() as usize] as i32
    }

    pub fn seek(&mut self, position: i32) -> i32 {
        self.cursor = position.clamp(0, 1000);
        self.index()
    }
}

// ---- feed ---------------------------------------------------------------
#[allow(dead_code)]
#[derive(Clone, Copy)]
pub struct FeedSample {
    pub seq: u32,
    pub value: i32,
    pub valid: bool,
}

#[derive(Clone, Copy)]
pub struct Feed {
    pub samples: [FeedSample; FEED_MAX],
    pub count: i32,
    pub last_seq: u32,
    pub missing: u32,
    pub duplicates: u32,
    pub started: bool,
}

impl Feed {
    pub fn new() -> Self {
        Feed {
            samples: [FeedSample { seq: 0, value: 0, valid: false }; FEED_MAX],
            count: 0,
            last_seq: 0,
            missing: 0,
            duplicates: 0,
            started: false,
        }
    }

    fn recount(&mut self) {
        if self.count == 0 { return; }
        let first = self.samples[0].seq;
        let last = self.samples[(self.count - 1) as usize].seq;
        let span = last - first + 1;
        self.missing = if span > self.count as u32 { span - self.count as u32 } else { 0 };
    }

    /// 1 accepted, 0 duplicate, -1 full.
    pub fn push(&mut self, seq: u32, value: i32, valid: bool) -> i32 {
        for i in 0..self.count as usize {
            if self.samples[i].seq == seq {
                self.duplicates += 1;
                return 0;
            }
        }
        if self.count as usize >= FEED_MAX { return -1; }
        let mut at = self.count as usize;
        while at > 0 && self.samples[at - 1].seq > seq {
            self.samples[at] = self.samples[at - 1];
            at -= 1;
        }
        self.samples[at] = FeedSample { seq, value, valid };
        self.count += 1;
        if !self.started || seq > self.last_seq {
            self.last_seq = seq;
            self.started = true;
        }
        self.recount();
        1
    }
}

// ---- light --------------------------------------------------------------
#[derive(Clone, Copy)]
pub struct Light {
    pub brightness: i32,
    pub temperature: i32,
    pub on: bool,
}

#[allow(dead_code)]
impl Light {
    pub fn new() -> Self {
        Light { brightness: 50, temperature: 50, on: true }
    }

    pub fn set_brightness(&mut self, value: i32) {
        self.brightness = value.clamp(0, 100);
        if self.brightness > 0 { self.on = true; }
    }

    pub fn set_temperature(&mut self, value: i32) {
        self.temperature = value.clamp(0, 100);
    }

    pub fn toggle(&mut self) -> bool {
        self.on = !self.on;
        self.on
    }

    pub fn warm(&self) -> i32 {
        if !self.on { 0 } else { self.brightness * (100 - self.temperature) * 10 / 100 }
    }

    pub fn cool(&self) -> i32 {
        if !self.on { 0 } else { self.brightness * self.temperature * 10 / 100 }
    }
}

// ---- keypad -------------------------------------------------------------
pub fn pow10(digits: i32) -> i32 {
    let mut value = 1;
    let mut digits = digits;
    while digits > 0 {
        value *= 10;
        digits -= 1;
    }
    value
}

#[derive(Clone, Copy)]
pub struct Keypad {
    pub text: [u8; KEYPAD_MAX + 1],
    pub length: usize,
    pub min: i32,
    pub max: i32,
    pub step: i32,
    pub decimals: i32,
}

#[allow(dead_code)]
impl Keypad {
    pub fn new(min: i32, max: i32, step: i32, decimals: i32, initial: i32) -> Self {
        let decimals = decimals.clamp(0, 3);
        let mut keypad = Keypad {
            text: [0; KEYPAD_MAX + 1],
            length: 0,
            min,
            max,
            step: if step > 0 { step } else { 1 },
            decimals,
        };
        let initial = initial.clamp(min, max);
        let abs = if initial < 0 { (-(initial + 1) as u32) + 1 } else { initial as u32 };
        let scale = pow10(decimals) as u32;
        let mut whole = (abs / scale) as i32;
        let frac = (abs % scale) as i32;
        let mut at = 0;
        if initial < 0 {
            keypad.text[at] = b'-';
            at += 1;
        }
        let mut digits = [0u8; 12];
        let mut n = 0;
        if whole == 0 {
            digits[n] = b'0';
            n += 1;
        }
        while whole > 0 {
            digits[n] = b'0' + (whole % 10) as u8;
            n += 1;
            whole /= 10;
        }
        while n > 0 {
            n -= 1;
            keypad.text[at] = digits[n];
            at += 1;
        }
        if decimals > 0 {
            keypad.text[at] = b'.';
            at += 1;
            let mut div = pow10(decimals - 1);
            while div > 0 {
                keypad.text[at] = b'0' + ((frac / div) % 10) as u8;
                at += 1;
                div /= 10;
            }
        }
        keypad.length = at;
        keypad
    }

    pub fn as_str(&self) -> &str {
        core::str::from_utf8(&self.text[..self.length]).unwrap_or("?")
    }

    fn dot_index(&self) -> Option<usize> {
        (0..self.length).find(|&i| self.text[i] == b'.')
    }

    pub fn digit(&mut self, digit: i32) -> bool {
        if !(0..=9).contains(&digit) || self.length >= KEYPAD_MAX { return false; }
        if let Some(dot) = self.dot_index() {
            if self.length - dot - 1 >= self.decimals as usize { return false; }
        }
        self.text[self.length] = b'0' + digit as u8;
        self.length += 1;
        true
    }

    pub fn dot(&mut self) -> bool {
        if self.decimals <= 0 || self.length >= KEYPAD_MAX || self.dot_index().is_some() {
            return false;
        }
        self.text[self.length] = b'.';
        self.length += 1;
        true
    }

    pub fn sign(&mut self) -> bool {
        if self.length == 0 { return false; }
        if self.text[0] == b'-' {
            for i in 0..self.length {
                self.text[i] = self.text[i + 1];
            }
            self.length -= 1;
        } else if self.length < KEYPAD_MAX {
            for i in (0..=self.length).rev() {
                self.text[i + 1] = self.text[i];
            }
            self.text[0] = b'-';
            self.length += 1;
        } else {
            return false;
        }
        true
    }

    pub fn backspace(&mut self) -> bool {
        if self.length == 0 { return false; }
        self.length -= 1;
        self.text[self.length] = 0;
        true
    }

    pub fn clear(&mut self) {
        self.length = 0;
        self.text[0] = 0;
    }

    pub fn value(&self) -> i32 {
        if self.length == 0 { return 0; }
        let mut sign = 1i64;
        let mut i = 0;
        if self.text[0] == b'-' {
            sign = -1;
            i = 1;
        }
        let mut dot = false;
        let mut frac_digits = 0;
        let mut whole = 0i64;
        let mut frac = 0i64;
        while i < self.length {
            let c = self.text[i];
            i += 1;
            if c == b'.' {
                dot = true;
                continue;
            }
            if !c.is_ascii_digit() { continue; }
            if !dot {
                whole = whole * 10 + (c - b'0') as i64;
            } else if frac_digits < self.decimals {
                frac = frac * 10 + (c - b'0') as i64;
                frac_digits += 1;
            }
        }
        while frac_digits < self.decimals {
            frac *= 10;
            frac_digits += 1;
        }
        (sign * (whole * pow10(self.decimals) as i64 + frac)) as i32
    }

    pub fn valid(&self) -> bool {
        if self.length == 0 { return false; }
        let value = self.value();
        if value < self.min || value > self.max { return false; }
        if self.step > 0 && (value - self.min) % self.step != 0 { return false; }
        true
    }

    pub fn commit(&self) -> Option<i32> {
        if self.valid() { Some(self.value()) } else { None }
    }
}

// ---- responsive layout --------------------------------------------------
pub const SHAPE_RECT: i32 = 0;
pub const SHAPE_ROUND: i32 = 1;

pub const LAYOUT_SPLIT: u32 = 1;
pub const LAYOUT_STACK: u32 = 2;
pub const LAYOUT_COMPACT: u32 = 4;
pub const LAYOUT_CLOCK_CENTER: u32 = 8;
pub const LAYOUT_TEXT: u32 = 16;
pub const LAYOUT_LARGE_TOUCH: u32 = 32;

#[derive(Clone, Copy)]
pub struct Layout {
    pub width: i32,
    pub height: i32,
    pub shape: i32,
    pub columns: i32,
    pub pad: i32,
    pub touch_target: i32,
    pub flags: u32,
}

pub fn layout(width: i32, height: i32, shape: i32) -> Layout {
    let mut out = Layout { width: 0, height: 0, shape: 0, columns: 0, pad: 0, touch_target: 0, flags: 0 };
    if width <= 0 || height <= 0 { return out; }
    out.width = width;
    out.height = height;
    out.shape = shape;
    let short_side = width.min(height);
    let long_side = width.max(height);
    let aspect = long_side * 100 / short_side.max(1);
    out.columns = if width >= 256 && aspect >= 190 { 2 } else { 1 };
    out.flags = if out.columns == 2 { LAYOUT_SPLIT } else { LAYOUT_STACK };
    if short_side <= 160 { out.flags |= LAYOUT_COMPACT; }
    if shape == SHAPE_ROUND { out.flags |= LAYOUT_CLOCK_CENTER; }
    if short_side >= 200 { out.flags |= LAYOUT_TEXT; }
    if short_side >= 240 { out.flags |= LAYOUT_LARGE_TOUCH; }
    out.pad = 8 + short_side / 40;
    out.touch_target = (short_side / 6).clamp(24, 64);
    out
}

// ---- palette ------------------------------------------------------------
#[allow(dead_code)]
#[derive(Clone, Copy)]
pub struct Theme {
    pub bg: u16,
    pub panel: u16,
    pub text: u16,
    pub muted: u16,
    pub accent: u16,
    pub curve: u16,
}

pub fn rgb565(r: i32, g: i32, b: i32) -> u16 {
    let r = r.clamp(0, 255);
    let g = g.clamp(0, 255);
    let b = b.clamp(0, 255);
    (((r * 31 / 255) << 11) | ((g * 63 / 255) << 5) | (b * 31 / 255)) as u16
}

pub fn luma(color: u16) -> i32 {
    let r = ((color >> 11) & 31) as i32 * 255 / 31;
    let g = ((color >> 5) & 63) as i32 * 255 / 63;
    let b = (color & 31) as i32 * 255 / 31;
    (r * 77 + g * 150 + b * 29) >> 8
}

pub fn contrast(a: u16, b: u16) -> i32 {
    let diff = (luma(a) - luma(b)).abs();
    diff * 1000 / 255
}

pub fn theme(index: i32) -> Theme {
    match index {
        1 => Theme {
            bg: rgb565(10, 24, 40),
            panel: rgb565(18, 40, 60),
            text: rgb565(240, 248, 255),
            muted: rgb565(130, 150, 170),
            accent: rgb565(84, 225, 206),
            curve: rgb565(255, 174, 108),
        },
        2 => Theme { bg: 0x0000, panel: 0x1082, text: 0xFFFF, muted: 0x4208, accent: 0x07FF, curve: 0xFD20 },
        3 => Theme {
            bg: rgb565(30, 20, 10),
            panel: rgb565(50, 34, 18),
            text: 0xFFFF,
            muted: rgb565(180, 150, 110),
            accent: 0xFD20,
            curve: rgb565(255, 120, 40),
        },
        _ => Theme {
            bg: rgb565(245, 238, 225),
            panel: rgb565(255, 250, 240),
            text: rgb565(40, 35, 30),
            muted: rgb565(140, 130, 120),
            accent: rgb565(80, 140, 160),
            curve: rgb565(200, 120, 80),
        },
    }
}
