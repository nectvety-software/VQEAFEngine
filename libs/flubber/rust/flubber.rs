//! `flubber` - Rust port of Flubber.
//!
//! Original: <https://github.com/Appolica/Flubber> (Apache-2.0), the Android
//! animation library inspired by Spring (iOS): 41 animation presets, 31
//! curves (29 cubic-bezier interpolators, a spring and linear), an
//! `AnimationBody` builder and `Animator` lifecycle listeners.
//!
//! The port keeps the same model without Android views:
//!
//! - presets and curves are enums with the original names;
//! - `ease()` evaluates the curve exactly like `PathInterpolatorCompat`
//!   (Newton solve of the cubic bezier) and like `SpringInterpolator`
//!   (`1 - e^(-damping*x*10) * cos(velocity*x*10)`);
//! - `Body` mirrors `AnimationBody` (force, damping, velocity, start/end
//!   translation and scale, duration, delay, repeat count/mode);
//! - `Animator` mirrors `ValueAnimator` + `AnimatorListener` (start, repeat,
//!   end, cancel) and yields a [`Transform`] instead of touching a View.
//!
//! `no_std` has no `cos`/`exp`, so both are small polynomial approximations
//! (same in the C header). Lengths are dp; set `Body::density` to convert to
//! canvas px (1.0 keeps dp == px).

#![allow(dead_code)]

pub const FRACTIONS: [f32; 6] = [0.0, 0.2, 0.4, 0.6, 0.8, 1.0];

// ---------------------------------------------------------------- math

fn fabs(x: f32) -> f32 {
    if x < 0.0 { -x } else { x }
}

fn fmin(a: f32, b: f32) -> f32 {
    if a < b { a } else { b }
}

fn fmax(a: f32, b: f32) -> f32 {
    if a > b { a } else { b }
}

fn lerp(a: f32, b: f32, t: f32) -> f32 {
    a + (b - a) * t
}

/// Cubic bezier value for p0=0, p3=1.
fn bezier_at(t: f32, p1: f32, p2: f32) -> f32 {
    let inv = 1.0 - t;
    3.0 * inv * inv * t * p1 + 3.0 * inv * t * t * p2 + t * t * t
}

fn bezier_slope(t: f32, p1: f32, p2: f32) -> f32 {
    let inv = 1.0 - t;
    3.0 * inv * inv * p1 + 6.0 * inv * t * (p2 - p1) + 3.0 * t * t * (1.0 - p2)
}

/// PathInterpolatorCompat.create(x1, y1, x2, y2) evaluated at `x`.
pub fn bezier(x1: f32, y1: f32, x2: f32, y2: f32, x: f32) -> f32 {
    if x <= 0.0 {
        return 0.0;
    }
    if x >= 1.0 {
        return 1.0;
    }
    let mut t = x;
    let mut i = 0;
    while i < 8 {
        let error = bezier_at(t, x1, x2) - x;
        let slope = bezier_slope(t, x1, x2);
        if fabs(slope) < 1.0e-6 {
            break;
        }
        t -= error / slope;
        t = fmin(fmax(t, 0.0), 1.0);
        i += 1;
    }
    bezier_at(t, y1, y2)
}

/// `e^(-x)` for x >= 0, by repeated squaring of a Taylor series.
pub fn exp_neg(x: f32) -> f32 {
    let x = fmax(x, 0.0);
    let u = x / 16.0;
    let mut term = 1.0f32;
    let mut sum = 1.0f32;
    let mut n = 1;
    while n <= 6 {
        term *= -u / n as f32;
        sum += term;
        n += 1;
    }
    let mut result = sum;
    let mut i = 0;
    while i < 4 {
        result *= result;
        i += 1;
    }
    result
}

/// `cos(x)` with range reduction and a Taylor series.
pub fn cos_approx(x: f32) -> f32 {
    const TWO_PI: f32 = 6.2831855;
    const PI: f32 = 3.1415927;
    let mut x = x % TWO_PI;
    if x < 0.0 {
        x += TWO_PI;
    }
    if x > PI {
        x = TWO_PI - x;
    }
    let x2 = x * x;
    let mut term = 1.0f32;
    let mut sum = 1.0f32;
    let mut n = 1;
    while n <= 8 {
        term *= -x2 / ((2 * n) as f32 * (2 * n - 1) as f32);
        sum += term;
        n += 1;
    }
    sum
}

// ---------------------------------------------------------------- curves

/// The 31 curves of `Flubber.Curve`.
#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Curve {
    BzrEaseIn,
    BzrEaseOut,
    BzrEaseInOut,
    BzrLinear,
    BzrSpring,
    BzrEaseInSine,
    BzrEaseOutSine,
    BzrEaseInOutSine,
    BzrEaseInQuad,
    BzrEaseOutQuad,
    BzrEaseInOutQuad,
    BzrEaseInCubic,
    BzrEaseOutCubic,
    BzrEaseInOutCubic,
    BzrEaseInQuart,
    BzrEaseOutQuart,
    BzrEaseInOutQuart,
    BzrEaseInQuint,
    BzrEaseOutQuint,
    BzrEaseInOutQuint,
    BzrEaseInExpo,
    BzrEaseOutExpo,
    BzrEaseInOutExpo,
    BzrEaseInCirc,
    BzrEaseOutCirc,
    BzrEaseInOutCirc,
    BzrEaseInBack,
    BzrEaseOutBack,
    BzrEaseInOutBack,
    Spring,
    Linear,
}

pub const CURVES: [Curve; 31] = [
    Curve::BzrEaseIn, Curve::BzrEaseOut, Curve::BzrEaseInOut, Curve::BzrLinear,
    Curve::BzrSpring, Curve::BzrEaseInSine, Curve::BzrEaseOutSine,
    Curve::BzrEaseInOutSine, Curve::BzrEaseInQuad, Curve::BzrEaseOutQuad,
    Curve::BzrEaseInOutQuad, Curve::BzrEaseInCubic, Curve::BzrEaseOutCubic,
    Curve::BzrEaseInOutCubic, Curve::BzrEaseInQuart, Curve::BzrEaseOutQuart,
    Curve::BzrEaseInOutQuart, Curve::BzrEaseInQuint, Curve::BzrEaseOutQuint,
    Curve::BzrEaseInOutQuint, Curve::BzrEaseInExpo, Curve::BzrEaseOutExpo,
    Curve::BzrEaseInOutExpo, Curve::BzrEaseInCirc, Curve::BzrEaseOutCirc,
    Curve::BzrEaseInOutCirc, Curve::BzrEaseInBack, Curve::BzrEaseOutBack,
    Curve::BzrEaseInOutBack, Curve::Spring, Curve::Linear,
];

impl Curve {
    pub fn name(self) -> &'static str {
        match self {
            Curve::BzrEaseIn => "BZR_EASE_IN",
            Curve::BzrEaseOut => "BZR_EASE_OUT",
            Curve::BzrEaseInOut => "BZR_EASE_IN_OUT",
            Curve::BzrLinear => "BZR_LINEAR",
            Curve::BzrSpring => "BZR_SPRING",
            Curve::BzrEaseInSine => "BZR_EASE_IN_SINE",
            Curve::BzrEaseOutSine => "BZR_EASE_OUT_SINE",
            Curve::BzrEaseInOutSine => "BZR_EASE_IN_OUT_SINE",
            Curve::BzrEaseInQuad => "BZR_EASE_IN_QUAD",
            Curve::BzrEaseOutQuad => "BZR_EASE_OUT_QUAD",
            Curve::BzrEaseInOutQuad => "BZR_EASE_IN_OUT_QUAD",
            Curve::BzrEaseInCubic => "BZR_EASE_IN_CUBIC",
            Curve::BzrEaseOutCubic => "BZR_EASE_OUT_CUBIC",
            Curve::BzrEaseInOutCubic => "BZR_EASE_IN_OUT_CUBIC",
            Curve::BzrEaseInQuart => "BZR_EASE_IN_QUART",
            Curve::BzrEaseOutQuart => "BZR_EASE_OUT_QUART",
            Curve::BzrEaseInOutQuart => "BZR_EASE_IN_OUT_QUART",
            Curve::BzrEaseInQuint => "BZR_EASE_IN_QUINT",
            Curve::BzrEaseOutQuint => "BZR_EASE_OUT_QUINT",
            Curve::BzrEaseInOutQuint => "BZR_EASE_IN_OUT_QUINT",
            Curve::BzrEaseInExpo => "BZR_EASE_IN_EXPO",
            Curve::BzrEaseOutExpo => "BZR_EASE_OUT_EXPO",
            Curve::BzrEaseInOutExpo => "BZR_EASE_IN_OUT_EXPO",
            Curve::BzrEaseInCirc => "BZR_EASE_IN_CIRC",
            Curve::BzrEaseOutCirc => "BZR_EASE_OUT_CIRC",
            Curve::BzrEaseInOutCirc => "BZR_EASE_IN_OUT_CIRC",
            Curve::BzrEaseInBack => "BZR_EASE_IN_BACK",
            Curve::BzrEaseOutBack => "BZR_EASE_OUT_BACK",
            Curve::BzrEaseInOutBack => "BZR_EASE_IN_OUT_BACK",
            Curve::Spring => "SPRING",
            Curve::Linear => "LINEAR",
        }
    }

    pub fn from_name(name: &str) -> Option<Curve> {
        for curve in CURVES {
            if name.eq_ignore_ascii_case(curve.name()) {
                return Some(curve);
            }
        }
        None
    }

    /// Bezier control points (x1, y1, x2, y2); `None` for spring/linear.
    pub fn bezier_points(self) -> Option<[f32; 4]> {
        let points = match self {
            Curve::BzrEaseIn => [0.42, 0.0, 1.0, 1.0],
            Curve::BzrEaseOut => [0.0, 0.0, 0.58, 1.0],
            Curve::BzrEaseInOut => [0.42, 0.0, 0.58, 1.0],
            Curve::BzrLinear => [0.0, 0.0, 1.0, 1.0],
            Curve::BzrEaseInSine => [0.47, 0.0, 0.745, 0.715],
            Curve::BzrEaseOutSine => [0.39, 0.575, 0.565, 1.0],
            Curve::BzrEaseInOutSine => [0.445, 0.05, 0.55, 0.95],
            Curve::BzrEaseInQuad => [0.55, 0.085, 0.68, 0.53],
            Curve::BzrEaseOutQuad => [0.25, 0.46, 0.45, 0.94],
            Curve::BzrEaseInOutQuad => [0.455, 0.03, 0.515, 0.955],
            Curve::BzrEaseInCubic => [0.55, 0.055, 0.675, 0.19],
            Curve::BzrEaseOutCubic => [0.215, 0.61, 0.355, 1.0],
            Curve::BzrEaseInOutCubic => [0.645, 0.045, 0.355, 1.0],
            Curve::BzrEaseInQuart => [0.895, 0.03, 0.685, 0.22],
            Curve::BzrEaseOutQuart => [0.165, 0.84, 0.44, 1.0],
            Curve::BzrEaseInOutQuart => [0.77, 0.0, 0.175, 1.0],
            Curve::BzrEaseInQuint => [0.755, 0.05, 0.855, 0.06],
            Curve::BzrEaseOutQuint => [0.23, 1.0, 0.32, 1.0],
            Curve::BzrEaseInOutQuint => [0.86, 0.0, 0.07, 1.0],
            Curve::BzrEaseInExpo => [0.95, 0.05, 0.795, 0.035],
            Curve::BzrEaseOutExpo => [0.19, 1.0, 0.22, 1.0],
            Curve::BzrEaseInOutExpo => [1.0, 0.0, 0.0, 1.0],
            Curve::BzrEaseInCirc => [0.6, 0.04, 0.98, 0.335],
            Curve::BzrEaseOutCirc => [0.075, 0.82, 0.165, 1.0],
            Curve::BzrEaseInOutCirc => [0.785, 0.135, 0.15, 0.86],
            Curve::BzrEaseInBack => [0.6, -0.28, 0.735, 0.045],
            Curve::BzrEaseOutBack => [0.175, 0.885, 0.32, 1.275],
            Curve::BzrEaseInOutBack => [0.68, -0.55, 0.265, 1.55],
            _ => return None,
        };
        Some(points)
    }
}

/// Evaluates a curve at `x` in 0..=1, like `Interpolator.getInterpolation`.
/// `Spring` uses the body's damping/velocity, `BzrSpring` its force.
pub fn ease(curve: Curve, x: f32, force: f32, damping: f32, velocity: f32) -> f32 {
    if let Some(p) = curve.bezier_points() {
        return bezier(p[0], p[1], p[2], p[3], x);
    }
    match curve {
        Curve::Spring => {
            // 1 - e^(-damping*x*10) * cos(velocity*x*10)
            let normalized = exp_neg(damping * x * 10.0) * cos_approx(velocity * x * 10.0);
            1.0 - normalized
        }
        Curve::BzrSpring => {
            let control = 1.1 + force / 3.0;
            bezier(0.5, control, 1.0, 1.0, x)
        }
        _ => x,
    }
}

// --------------------------------------------------------------- presets

/// The 41 animation presets of `Flubber.AnimationPreset`.
#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Preset {
    SlideLeft,
    SlideOutLeft,
    SlideRight,
    SlideOutRight,
    SlideDown,
    SlideOutDown,
    SlideUp,
    SlideOutUp,
    SqueezeLeft,
    SqueezeRight,
    SqueezeDown,
    SqueezeUp,
    FadeIn,
    FadeOut,
    FadeOutIn,
    FadeInLeft,
    FadeOutLeft,
    FadeInRight,
    FadeOutRight,
    FadeInDown,
    FadeOutDown,
    FadeInUp,
    FadeOutUp,
    ZoomIn,
    ZoomOut,
    Fall,
    Shake,
    Pop,
    FlipX,
    FlipY,
    Morph,
    Squeeze,
    Flash,
    Wobble,
    Swing,
    Alpha,
    Rotation,
    TranslationX,
    TranslationY,
    ScaleX,
    ScaleY,
}

pub const PRESETS: [Preset; 41] = [
    Preset::SlideLeft, Preset::SlideOutLeft, Preset::SlideRight, Preset::SlideOutRight,
    Preset::SlideDown, Preset::SlideOutDown, Preset::SlideUp, Preset::SlideOutUp,
    Preset::SqueezeLeft, Preset::SqueezeRight, Preset::SqueezeDown, Preset::SqueezeUp,
    Preset::FadeIn, Preset::FadeOut, Preset::FadeOutIn, Preset::FadeInLeft,
    Preset::FadeOutLeft, Preset::FadeInRight, Preset::FadeOutRight, Preset::FadeInDown,
    Preset::FadeOutDown, Preset::FadeInUp, Preset::FadeOutUp, Preset::ZoomIn,
    Preset::ZoomOut, Preset::Fall, Preset::Shake, Preset::Pop, Preset::FlipX,
    Preset::FlipY, Preset::Morph, Preset::Squeeze, Preset::Flash, Preset::Wobble,
    Preset::Swing, Preset::Alpha, Preset::Rotation, Preset::TranslationX,
    Preset::TranslationY, Preset::ScaleX, Preset::ScaleY,
];

impl Preset {
    pub fn name(self) -> &'static str {
        match self {
            Preset::SlideLeft => "SLIDE_LEFT",
            Preset::SlideOutLeft => "SLIDE_OUT_LEFT",
            Preset::SlideRight => "SLIDE_RIGHT",
            Preset::SlideOutRight => "SLIDE_OUT_RIGHT",
            Preset::SlideDown => "SLIDE_DOWN",
            Preset::SlideOutDown => "SLIDE_OUT_DOWN",
            Preset::SlideUp => "SLIDE_UP",
            Preset::SlideOutUp => "SLIDE_OUT_UP",
            Preset::SqueezeLeft => "SQUEEZE_LEFT",
            Preset::SqueezeRight => "SQUEEZE_RIGHT",
            Preset::SqueezeDown => "SQUEEZE_DOWN",
            Preset::SqueezeUp => "SQUEEZE_UP",
            Preset::FadeIn => "FADE_IN",
            Preset::FadeOut => "FADE_OUT",
            Preset::FadeOutIn => "FADE_OUT_IN",
            Preset::FadeInLeft => "FADE_IN_LEFT",
            Preset::FadeOutLeft => "FADE_OUT_LEFT",
            Preset::FadeInRight => "FADE_IN_RIGHT",
            Preset::FadeOutRight => "FADE_OUT_RIGHT",
            Preset::FadeInDown => "FADE_IN_DOWN",
            Preset::FadeOutDown => "FADE_OUT_DOWN",
            Preset::FadeInUp => "FADE_IN_UP",
            Preset::FadeOutUp => "FADE_OUT_UP",
            Preset::ZoomIn => "ZOOM_IN",
            Preset::ZoomOut => "ZOOM_OUT",
            Preset::Fall => "FALL",
            Preset::Shake => "SHAKE",
            Preset::Pop => "POP",
            Preset::FlipX => "FLIP_X",
            Preset::FlipY => "FLIP_Y",
            Preset::Morph => "MORPH",
            Preset::Squeeze => "SQUEEZE",
            Preset::Flash => "FLASH",
            Preset::Wobble => "WOBBLE",
            Preset::Swing => "SWING",
            Preset::Alpha => "ALPHA",
            Preset::Rotation => "ROTATION",
            Preset::TranslationX => "TRANSLATION_X",
            Preset::TranslationY => "TRANSLATION_Y",
            Preset::ScaleX => "SCALE_X",
            Preset::ScaleY => "SCALE_Y",
        }
    }

    pub fn from_name(name: &str) -> Option<Preset> {
        for preset in PRESETS {
            if name.eq_ignore_ascii_case(preset.name()) {
                return Some(preset);
            }
        }
        None
    }

    /// The interpolator each provider defaults to (BaseProvider default is
    /// BZR_EASE_IN; slide/squeeze/fade providers use SPRING, Rotation uses
    /// LINEAR).
    pub fn default_curve(self) -> Curve {
        match self {
            Preset::Rotation => Curve::Linear,
            Preset::SlideLeft | Preset::SlideOutLeft | Preset::SlideRight
            | Preset::SlideOutRight | Preset::SlideDown | Preset::SlideOutDown
            | Preset::SlideUp | Preset::SlideOutUp | Preset::SqueezeLeft
            | Preset::SqueezeRight | Preset::SqueezeDown | Preset::SqueezeUp
            | Preset::FadeInLeft | Preset::FadeOutLeft | Preset::FadeInRight
            | Preset::FadeOutRight | Preset::FadeInDown | Preset::FadeOutDown
            | Preset::FadeInUp | Preset::FadeOutUp => Curve::Spring,
            _ => Curve::BzrEaseIn,
        }
    }
}

// ---------------------------------------------------------------- body

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum RepeatMode {
    Restart,
    Reverse,
}

/// Mirrors `AnimationBody`.
#[derive(Clone, Copy)]
pub struct Body {
    pub preset: Preset,
    pub curve: Curve,
    pub duration_ms: u32,
    pub delay_ms: u32,
    pub repeat_count: u32,
    pub repeat_mode: RepeatMode,
    pub force: f32,
    pub damping: f32,
    pub velocity: f32,
    pub start_x: f32,
    pub end_x: f32,
    pub start_y: f32,
    pub end_y: f32,
    pub start_scale_x: f32,
    pub end_scale_x: f32,
    pub start_scale_y: f32,
    pub end_scale_y: f32,
    /// Distance used by FALL (the screen height in the original).
    pub fall_distance: f32,
    /// dp -> canvas px factor (1.0 keeps dp == px).
    pub density: f32,
    pub auto_start: bool,
}

impl Body {
    pub fn new(preset: Preset) -> Self {
        Self {
            preset,
            curve: preset.default_curve(),
            duration_ms: 700,
            delay_ms: 0,
            repeat_count: 0,
            repeat_mode: RepeatMode::Restart,
            force: 1.0,
            damping: 0.7,
            velocity: 0.7,
            start_x: 0.0,
            end_x: 0.0,
            start_y: 0.0,
            end_y: 0.0,
            start_scale_x: 1.0,
            end_scale_x: 1.0,
            start_scale_y: 1.0,
            end_scale_y: 1.0,
            fall_distance: 1000.0,
            density: 1.0,
            auto_start: false,
        }
    }

    pub fn curve(mut self, curve: Curve) -> Self {
        self.curve = curve;
        self
    }

    pub fn duration(mut self, duration_ms: u32) -> Self {
        self.duration_ms = duration_ms;
        self
    }

    pub fn delay(mut self, delay_ms: u32) -> Self {
        self.delay_ms = delay_ms;
        self
    }

    pub fn repeat(mut self, repeat_count: u32, repeat_mode: RepeatMode) -> Self {
        self.repeat_count = repeat_count;
        self.repeat_mode = repeat_mode;
        self
    }

    pub fn force(mut self, force: f32) -> Self {
        self.force = force;
        self
    }

    pub fn damping(mut self, damping: f32) -> Self {
        self.damping = damping;
        self
    }

    pub fn velocity(mut self, velocity: f32) -> Self {
        self.velocity = velocity;
        self
    }

    pub fn translate_x(mut self, start: f32, end: f32) -> Self {
        self.start_x = start;
        self.end_x = end;
        self
    }

    pub fn translate_y(mut self, start: f32, end: f32) -> Self {
        self.start_y = start;
        self.end_y = end;
        self
    }

    pub fn scale_x(mut self, start: f32, end: f32) -> Self {
        self.start_scale_x = start;
        self.end_scale_x = end;
        self
    }

    pub fn scale_y(mut self, start: f32, end: f32) -> Self {
        self.start_scale_y = start;
        self.end_scale_y = end;
        self
    }

    pub fn density(mut self, density: f32) -> Self {
        self.density = density;
        self
    }

    pub fn fall_distance(mut self, distance: f32) -> Self {
        self.fall_distance = distance;
        self
    }

    pub fn auto_start(mut self, auto_start: bool) -> Self {
        self.auto_start = auto_start;
        self
    }

    /// The repeat count/mode the original providers actually use (FadeOutIn
    /// and Flash override them).
    pub fn effective_repeat(&self) -> (u32, RepeatMode) {
        match self.preset {
            Preset::FadeOutIn => (self.repeat_count * 2 + 1, RepeatMode::Reverse),
            Preset::Flash => (
                if self.repeat_count == 0 { 3 } else { self.repeat_count * 3 },
                RepeatMode::Reverse,
            ),
            _ => (self.repeat_count, self.repeat_mode),
        }
    }

    pub fn create(&self) -> Animator {
        Animator::new(*self)
    }
}

// ------------------------------------------------------------- transform

/// What the original animation writes onto the View.
#[derive(Clone, Copy, PartialEq)]
pub struct Transform {
    pub alpha: f32,
    pub rotation: f32,
    pub rotation_x: f32,
    pub rotation_y: f32,
    pub translation_x: f32,
    pub translation_y: f32,
    pub scale_x: f32,
    pub scale_y: f32,
}

impl Default for Transform {
    fn default() -> Self {
        Self {
            alpha: 1.0,
            rotation: 0.0,
            rotation_x: 0.0,
            rotation_y: 0.0,
            translation_x: 0.0,
            translation_y: 0.0,
            scale_x: 1.0,
            scale_y: 1.0,
        }
    }
}

/// Android `KeyFrameUtil.getKeyFrames`: linear between key values.
fn keyframe(values: &[f32; 6], t: f32) -> f32 {
    let t = fmin(fmax(t, 0.0), 1.0);
    let mut i = 0;
    while i + 1 < FRACTIONS.len() && t > FRACTIONS[i + 1] {
        i += 1;
    }
    if i + 1 >= FRACTIONS.len() {
        return values[FRACTIONS.len() - 1];
    }
    let span = FRACTIONS[i + 1] - FRACTIONS[i];
    let local = if span > 0.0 { (t - FRACTIONS[i]) / span } else { 0.0 };
    lerp(values[i], values[i + 1], local)
}

const DEG: f32 = 57.2957795;

/// Samples a preset at eased fraction `t` (0..=1).
pub fn sample(preset: Preset, body: &Body, t: f32) -> Transform {
    let mut out = Transform::default();
    let force = body.force;
    let density = body.density;
    let t = fmin(fmax(t, 0.0), 1.0);
    let direction = |distance: f32| distance * density;
    match preset {
        Preset::SlideLeft => out.translation_x = lerp(direction(800.0), 0.0, t),
        Preset::SlideOutLeft => out.translation_x = lerp(0.0, direction(-800.0), t),
        Preset::SlideRight => out.translation_x = lerp(direction(-800.0), 0.0, t),
        Preset::SlideOutRight => out.translation_x = lerp(0.0, direction(800.0), t),
        Preset::SlideDown => out.translation_y = lerp(direction(-800.0), 0.0, t),
        Preset::SlideOutDown => out.translation_y = lerp(0.0, direction(800.0), t),
        Preset::SlideUp => out.translation_y = lerp(direction(800.0), 0.0, t),
        Preset::SlideOutUp => out.translation_y = lerp(0.0, direction(-800.0), t),
        Preset::SqueezeLeft => {
            out.translation_x = lerp(direction(800.0), 0.0, t);
            out.scale_x = lerp(3.0 * force, 1.0, t);
        }
        Preset::SqueezeRight => {
            out.translation_x = lerp(direction(-800.0), 0.0, t);
            out.scale_x = lerp(3.0 * force, 1.0, t);
        }
        Preset::SqueezeDown => {
            out.translation_y = lerp(direction(-800.0), 0.0, t);
            out.scale_y = lerp(3.0 * force, 1.0, t);
        }
        Preset::SqueezeUp => {
            out.translation_y = lerp(direction(800.0), 0.0, t);
            out.scale_y = lerp(3.0 * force, 1.0, t);
        }
        Preset::FadeIn => out.alpha = t,
        Preset::FadeOut | Preset::Flash => out.alpha = 1.0 - t,
        Preset::FadeOutIn => out.alpha = 1.0 - t,
        Preset::FadeInLeft => {
            out.alpha = t;
            out.translation_x = lerp(direction(300.0) * force, 0.0, t);
        }
        Preset::FadeOutLeft => {
            out.alpha = 1.0 - t;
            out.translation_x = lerp(0.0, direction(-300.0) * force, t);
        }
        Preset::FadeInRight => {
            out.alpha = t;
            out.translation_x = lerp(direction(-300.0) * force, 0.0, t);
        }
        Preset::FadeOutRight => {
            out.alpha = 1.0 - t;
            out.translation_x = lerp(0.0, direction(300.0) * force, t);
        }
        Preset::FadeInDown => {
            out.alpha = t;
            out.translation_y = lerp(direction(-300.0) * force, 0.0, t);
        }
        Preset::FadeOutDown => {
            out.alpha = 1.0 - t;
            out.translation_y = lerp(0.0, direction(300.0) * force, t);
        }
        Preset::FadeInUp => {
            out.alpha = t;
            out.translation_y = lerp(direction(300.0) * force, 0.0, t);
        }
        Preset::FadeOutUp => {
            out.alpha = 1.0 - t;
            out.translation_y = lerp(0.0, direction(-300.0) * force, t);
        }
        Preset::ZoomIn => {
            out.alpha = t;
            out.scale_x = lerp(2.0 * force, 1.0, t);
            out.scale_y = out.scale_x;
        }
        Preset::ZoomOut => {
            out.alpha = 1.0 - t;
            out.scale_x = lerp(1.0, 2.0 * force, t);
            out.scale_y = out.scale_x;
        }
        Preset::Fall => {
            out.translation_y = lerp(0.0, body.fall_distance * force, t);
            out.rotation = lerp(0.0, 15.0, t);
        }
        Preset::Shake => out.translation_x = keyframe(&[0.0, 30.0, -30.0, 30.0, 0.0, 0.0], t),
        Preset::Pop => {
            let value = keyframe(&[0.0, 0.2 * force, -0.2 * force, 0.2 * force, 0.0, 0.0], t);
            out.scale_x = 1.0 + value;
            out.scale_y = 1.0 + value;
        }
        Preset::FlipX => out.rotation_x = 180.0 * t,
        Preset::FlipY => out.rotation_y = 180.0 * t,
        Preset::Morph => {
            out.scale_x = keyframe(&[1.0, 1.3 * force, 0.7, 1.3 * force, 1.0, 1.0], t);
            out.scale_y = keyframe(&[1.0, 0.7, 1.3 * force, 0.7, 1.0, 1.0], t);
        }
        Preset::Squeeze => {
            out.scale_x = keyframe(&[1.0, 1.5 * force, 0.5, 1.5 * force, 1.0, 1.0], t);
            out.scale_y = keyframe(&[1.0, 0.5, 1.0, 0.5, 1.0, 1.0], t);
        }
        Preset::Wobble => {
            out.rotation = keyframe(&[0.0, 0.3 * force * DEG, -0.3 * force * DEG,
                                      0.3 * force * DEG, 0.0, 0.0], t);
            out.translation_x = keyframe(&[0.0, 30.0, -30.0, 30.0, 0.0, 0.0], t);
        }
        Preset::Swing => {
            out.rotation = keyframe(&[0.0, 0.3 * force * DEG, -0.3 * force * DEG,
                                      0.3 * force * DEG, 0.0, 0.0], t);
        }
        Preset::Alpha => out.alpha = t,
        Preset::Rotation => {
            out.rotation = keyframe(&[0.0, 0.3 * force * DEG, -0.3 * force * DEG,
                                      0.3 * force * DEG, 0.0, 0.0], t);
        }
        Preset::TranslationX => out.translation_x = lerp(body.start_x, body.end_x, t),
        Preset::TranslationY => out.translation_y = lerp(body.start_y, body.end_y, t),
        Preset::ScaleX => out.scale_x = lerp(body.start_scale_x, body.end_scale_x, t),
        Preset::ScaleY => out.scale_y = lerp(body.start_scale_y, body.end_scale_y, t),
    }
    out
}

// -------------------------------------------------------------- animator

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum AnimEvent {
    Start,
    Repeat,
    End,
    Cancel,
}

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum AnimState {
    Idle,
    Running,
    Ended,
    Cancelled,
}

const MAX_EVENTS: usize = 8;

/// Mirrors `ValueAnimator` + `AnimatorListener`.
pub struct Animator {
    body: Body,
    elapsed_ms: u32,
    state: AnimState,
    events: [Option<AnimEvent>; MAX_EVENTS],
    head: usize,
    tail: usize,
    last_cycle: u32,
    started: bool,
}

impl Animator {
    pub fn new(body: Body) -> Self {
        Self {
            body,
            elapsed_ms: 0,
            state: AnimState::Idle,
            events: [None; MAX_EVENTS],
            head: 0,
            tail: 0,
            last_cycle: 0,
            started: false,
        }
    }

    pub fn body(&self) -> &Body {
        &self.body
    }

    pub fn state(&self) -> AnimState {
        self.state
    }

    pub fn is_running(&self) -> bool {
        self.state == AnimState::Running
    }

    fn total_ms(&self) -> u32 {
        let (repeat, _) = self.body.effective_repeat();
        self.body.duration_ms.max(1).saturating_mul(repeat.saturating_add(1))
    }

    /// Starts the animation (the original `Animator.start()`).
    pub fn start(&mut self) {
        if self.state == AnimState::Running {
            return;
        }
        self.elapsed_ms = 0;
        self.last_cycle = 0;
        self.state = AnimState::Running;
        self.started = true;
        self.push(AnimEvent::Start);
    }

    /// Cancels a running animation (the original `Animator.cancel()`).
    pub fn cancel(&mut self) {
        if self.state == AnimState::Running {
            self.state = AnimState::Cancelled;
            self.push(AnimEvent::Cancel);
        }
    }

    /// Current eased fraction 0..=1 (within the whole timeline).
    pub fn fraction(&self) -> f32 {
        let duration = self.body.duration_ms.max(1);
        let elapsed = self.elapsed_ms.saturating_sub(self.body.delay_ms);
        let (repeat, mode) = self.body.effective_repeat();
        let total = duration.saturating_mul(repeat.saturating_add(1));
        if elapsed >= total {
            return if mode == RepeatMode::Reverse && (repeat + 1) % 2 == 0 { 0.0 } else { 1.0 };
        }
        let cycle = elapsed / duration;
        let within = (elapsed % duration) as f32 / duration as f32;
        if mode == RepeatMode::Reverse && cycle % 2 == 1 {
            1.0 - within
        } else {
            within
        }
    }

    /// The interpolated transform at the current time.
    pub fn value(&self) -> Transform {
        let raw = self.fraction();
        let eased = ease(self.body.curve, raw, self.body.force, self.body.damping,
                         self.body.velocity);
        sample(self.body.preset, &self.body, eased)
    }

    /// Advances the timeline by `dt_ms` and returns the new value.
    pub fn advance(&mut self, dt_ms: u32) -> Transform {
        if self.state != AnimState::Running {
            return self.value();
        }
        let duration = self.body.duration_ms.max(1);
        let total = self.total_ms();
        self.elapsed_ms = self.elapsed_ms.saturating_add(dt_ms);
        let elapsed = self.elapsed_ms.saturating_sub(self.body.delay_ms);
        let cycle = elapsed / duration;
        // Repeats fire at the boundaries between cycles only: the last
        // boundary ends the animation (End), it does not repeat.
        let (repeat, _) = self.body.effective_repeat();
        let limit = cycle.min(repeat);
        if elapsed > 0 {
            while self.last_cycle < limit {
                self.last_cycle += 1;
                self.push(AnimEvent::Repeat);
            }
        }
        if elapsed >= total {
            self.state = AnimState::Ended;
            self.push(AnimEvent::End);
        }
        self.value()
    }

    fn push(&mut self, event: AnimEvent) {
        let next = (self.head + 1) % MAX_EVENTS;
        if next == self.tail {
            self.tail = (self.tail + 1) % MAX_EVENTS;
        }
        self.events[self.head] = Some(event);
        self.head = next;
    }

    pub fn next_event(&mut self) -> Option<AnimEvent> {
        let event = self.events[self.tail];
        if event.is_some() {
            self.events[self.tail] = None;
            self.tail = (self.tail + 1) % MAX_EVENTS;
        }
        event
    }
}
