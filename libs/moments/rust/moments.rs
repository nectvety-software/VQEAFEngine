//! moments.rs - `no_std` reference for `qeaf_moments.h`.
//!
//! The integer animation core of the UI Moments collection
//! (github.com/guanno-ai/ui-moments): easing curves, a fixed-point spring, a
//! looping/ping-pong tween timeline, stagger delays and the 36-preset
//! catalogue. A painter (C or Rust) decides the shapes.

pub const ONE: u32 = 256;

pub const EASE_LINEAR: u8 = 0;
pub const EASE_OUT_QUAD: u8 = 1;
pub const EASE_IN_OUT_QUAD: u8 = 2;
pub const EASE_OUT_CUBIC: u8 = 3;
pub const EASE_IN_OUT_CUBIC: u8 = 4;
pub const EASE_OUT_BACK: u8 = 5;
pub const EASE_OUT_SINE: u8 = 6;
pub const EASE_IN_OUT_SINE: u8 = 7;

pub const TOGGLE: u8 = 0;
pub const MOMENTARY: u8 = 1;
pub const LOOP: u8 = 2;

#[derive(Clone, Copy)]
pub struct Preset {
    pub name: &'static str,
    pub duration_ms: u16,
    pub easing: u8,
    pub looped: bool,
    pub ping_pong: bool,
    pub kind: u8,
}

pub static PRESETS: &[Preset] = &[
    Preset { name: "Orbit Pair", duration_ms: 2400, easing: EASE_LINEAR, looped: true, ping_pong: false, kind: LOOP },
    Preset { name: "Switch", duration_ms: 320, easing: EASE_OUT_CUBIC, looped: false, ping_pong: false, kind: TOGGLE },
    Preset { name: "Like", duration_ms: 520, easing: EASE_OUT_BACK, looped: false, ping_pong: false, kind: MOMENTARY },
    Preset { name: "Play/Pause", duration_ms: 320, easing: EASE_IN_OUT_QUAD, looped: false, ping_pong: false, kind: TOGGLE },
    Preset { name: "Checkbox", duration_ms: 260, easing: EASE_OUT_BACK, looped: false, ping_pong: false, kind: TOGGLE },
    Preset { name: "Dash Ring", duration_ms: 1200, easing: EASE_LINEAR, looped: true, ping_pong: false, kind: LOOP },
    Preset { name: "Send", duration_ms: 520, easing: EASE_OUT_CUBIC, looped: false, ping_pong: false, kind: MOMENTARY },
    Preset { name: "Segmented", duration_ms: 260, easing: EASE_OUT_QUAD, looped: false, ping_pong: false, kind: TOGGLE },
    Preset { name: "Bookmark", duration_ms: 300, easing: EASE_OUT_BACK, looped: false, ping_pong: false, kind: TOGGLE },
    Preset { name: "Search", duration_ms: 400, easing: EASE_OUT_QUAD, looped: false, ping_pong: false, kind: MOMENTARY },
    Preset { name: "Submit", duration_ms: 700, easing: EASE_IN_OUT_CUBIC, looped: false, ping_pong: false, kind: MOMENTARY },
    Preset { name: "Menu", duration_ms: 300, easing: EASE_IN_OUT_QUAD, looped: false, ping_pong: false, kind: TOGGLE },
    Preset { name: "Copy", duration_ms: 420, easing: EASE_OUT_QUAD, looped: false, ping_pong: false, kind: MOMENTARY },
    Preset { name: "Slider", duration_ms: 1600, easing: EASE_IN_OUT_SINE, looped: true, ping_pong: true, kind: LOOP },
    Preset { name: "Dark Mode", duration_ms: 420, easing: EASE_IN_OUT_CUBIC, looped: false, ping_pong: false, kind: TOGGLE },
    Preset { name: "Wire Cube", duration_ms: 2600, easing: EASE_LINEAR, looped: true, ping_pong: false, kind: LOOP },
    Preset { name: "Add to Cart", duration_ms: 520, easing: EASE_OUT_BACK, looped: false, ping_pong: false, kind: MOMENTARY },
    Preset { name: "Follow", duration_ms: 360, easing: EASE_OUT_CUBIC, looped: false, ping_pong: false, kind: TOGGLE },
    Preset { name: "Pendulum", duration_ms: 1400, easing: EASE_IN_OUT_SINE, looped: true, ping_pong: true, kind: LOOP },
    Preset { name: "Download", duration_ms: 800, easing: EASE_OUT_CUBIC, looped: false, ping_pong: false, kind: MOMENTARY },
    Preset { name: "Twist Lines", duration_ms: 1100, easing: EASE_IN_OUT_QUAD, looped: true, ping_pong: false, kind: LOOP },
    Preset { name: "Favorite", duration_ms: 360, easing: EASE_OUT_BACK, looped: false, ping_pong: false, kind: TOGGLE },
    Preset { name: "Dot Ring", duration_ms: 1600, easing: EASE_LINEAR, looped: true, ping_pong: false, kind: LOOP },
    Preset { name: "Mute", duration_ms: 300, easing: EASE_OUT_QUAD, looped: false, ping_pong: false, kind: TOGGLE },
    Preset { name: "Stepper", duration_ms: 180, easing: EASE_OUT_QUAD, looped: false, ping_pong: false, kind: MOMENTARY },
    Preset { name: "Page Dots", duration_ms: 1800, easing: EASE_OUT_CUBIC, looped: true, ping_pong: false, kind: LOOP },
    Preset { name: "Star Trace", duration_ms: 1300, easing: EASE_IN_OUT_QUAD, looped: true, ping_pong: false, kind: LOOP },
    Preset { name: "Notify", duration_ms: 600, easing: EASE_OUT_BACK, looped: false, ping_pong: false, kind: MOMENTARY },
    Preset { name: "Refresh", duration_ms: 900, easing: EASE_LINEAR, looped: true, ping_pong: false, kind: LOOP },
    Preset { name: "Lock", duration_ms: 320, easing: EASE_OUT_BACK, looped: false, ping_pong: false, kind: TOGGLE },
    Preset { name: "Dot Grid", duration_ms: 1500, easing: EASE_OUT_QUAD, looped: true, ping_pong: false, kind: LOOP },
    Preset { name: "Add", duration_ms: 300, easing: EASE_OUT_BACK, looped: false, ping_pong: false, kind: TOGGLE },
    Preset { name: "Constellation", duration_ms: 2200, easing: EASE_IN_OUT_SINE, looped: true, ping_pong: false, kind: LOOP },
    Preset { name: "Pin", duration_ms: 360, easing: EASE_OUT_CUBIC, looped: false, ping_pong: false, kind: MOMENTARY },
    Preset { name: "Thumbs Up", duration_ms: 500, easing: EASE_OUT_BACK, looped: false, ping_pong: false, kind: MOMENTARY },
    Preset { name: "Square Trace", duration_ms: 1200, easing: EASE_IN_OUT_QUAD, looped: true, ping_pong: false, kind: LOOP },
];

pub fn preset(index: u8) -> Option<&'static Preset> {
    PRESETS.get(index as usize)
}

pub fn sin_quarter(p: u32) -> u32 {
    let p = p.min(256);
    let half = p / 2;
    4 * half * (256 - half) / 256
}

pub fn ease(easing: u8, t: u32) -> u32 {
    let t = t.min(256);
    match easing {
        EASE_OUT_QUAD => {
            let inv = 256 - t;
            256 - inv * inv / 256
        }
        EASE_IN_OUT_QUAD => {
            if t < 128 {
                2 * t * t / 256
            } else {
                let inv = 256 - t;
                256 - 2 * inv * inv / 256
            }
        }
        EASE_OUT_CUBIC => {
            let inv = 256 - t;
            256 - inv * inv * inv / 65536
        }
        EASE_IN_OUT_CUBIC => {
            if t < 128 {
                4 * t * t * t / 65536
            } else {
                let inv = 256 - t;
                256 - 4 * inv * inv * inv / 65536
            }
        }
        EASE_OUT_BACK => {
            let u = t as i32 - 256;
            let c1 = 435;
            let c3 = 691;
            (256 + (u * u * ((c3 * u) / 256 + c1)) / 65536) as u32
        }
        EASE_OUT_SINE => sin_quarter(t),
        EASE_IN_OUT_SINE => {
            if t < 128 {
                (256 - sin_quarter(256 - 2 * t)) / 2
            } else {
                (256 + sin_quarter(2 * t - 256)) / 2
            }
        }
        _ => t,
    }
}

#[derive(Clone, Copy)]
pub struct Spring {
    pub value: i32,
    pub velocity: i32,
    pub target: i32,
    pub stiffness: u16,
    pub damping: u16,
}

impl Spring {
    pub fn new(value: i32, stiffness: u16, damping: u16) -> Self {
        Spring { value, velocity: 0, target: value, stiffness, damping }
    }

    pub fn set_target(&mut self, target: i32) {
        self.target = target;
    }

    pub fn step(&mut self, dt_ms: u32) -> i32 {
        let dt = dt_ms.min(50) as i32;
        let force = (self.target - self.value) * self.stiffness as i32;
        self.velocity += force * dt / 1000;
        let damp = (1000 - self.damping as i32 * dt / 1000).max(0);
        self.velocity = self.velocity * damp / 1000;
        self.value += self.velocity * dt / 1000;
        self.value
    }
}

#[derive(Clone, Copy)]
pub struct Tween {
    pub duration_ms: u32,
    pub delay_ms: u32,
    pub elapsed_ms: u32,
    pub easing: u8,
    pub looped: bool,
    pub ping_pong: bool,
    pub done: bool,
}

impl Tween {
    pub fn new(duration_ms: u32, delay_ms: u32, easing: u8, looped: bool,
               ping_pong: bool) -> Self {
        Tween {
            duration_ms: duration_ms.max(1),
            delay_ms,
            elapsed_ms: 0,
            easing,
            looped,
            ping_pong,
            done: false,
        }
    }

    pub fn phase(&self) -> u32 {
        let mut t = self.elapsed_ms;
        if self.ping_pong {
            let span = self.duration_ms * 2;
            t %= span;
            if t >= self.duration_ms {
                t = span - t;
            }
        } else if t > self.duration_ms {
            t = self.duration_ms;
        }
        t * 256 / self.duration_ms
    }

    pub fn value(&self) -> u32 {
        ease(self.easing, self.phase())
    }

    pub fn step(&mut self, dt_ms: u32) -> u32 {
        if self.done {
            return self.value();
        }
        let mut dt = dt_ms;
        if self.delay_ms > 0 {
            if dt < self.delay_ms {
                self.delay_ms -= dt;
                return 0;
            }
            dt -= self.delay_ms;
            self.delay_ms = 0;
        }
        self.elapsed_ms += dt;
        let span = if self.ping_pong { self.duration_ms * 2 } else { self.duration_ms };
        if self.looped {
            self.elapsed_ms %= span;
        } else if self.elapsed_ms >= span {
            self.elapsed_ms = span;
            self.done = true;
        }
        self.value()
    }
}

pub fn stagger(index: u32, step_ms: u32) -> u32 {
    index * step_ms
}

pub fn phase(index: u8, elapsed_ms: u32) -> u32 {
    let Some(p) = preset(index) else { return 0 };
    let duration = p.duration_ms as u32;
    if duration == 0 {
        return 0;
    }
    let mut t = if p.looped {
        let span = if p.ping_pong { duration * 2 } else { duration };
        let mut t = elapsed_ms % span;
        if p.ping_pong && t > duration {
            t = span - t;
        }
        t
    } else {
        elapsed_ms.min(duration)
    };
    if t > duration {
        t = duration;
    }
    t * 256 / duration
}

pub fn phase_value(index: u8, elapsed_ms: u32) -> u32 {
    match preset(index) {
        Some(p) => ease(p.easing, phase(index, elapsed_ms)),
        None => 0,
    }
}

pub fn easing_name(easing: u8) -> &'static str {
    match easing {
        EASE_OUT_QUAD => "out-quad",
        EASE_IN_OUT_QUAD => "in-out-quad",
        EASE_OUT_CUBIC => "out-cubic",
        EASE_IN_OUT_CUBIC => "in-out-cubic",
        EASE_OUT_BACK => "out-back",
        EASE_OUT_SINE => "out-sine",
        EASE_IN_OUT_SINE => "in-out-sine",
        _ => "linear",
    }
}

pub fn kind_name(kind: u8) -> &'static str {
    match kind {
        TOGGLE => "toggle",
        MOMENTARY => "momentary",
        LOOP => "loop",
        _ => "unknown",
    }
}
