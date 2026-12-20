//! `responsive` - responsive layout, interaction and frame-pacing metrics for
//! QEAF native Rust apps.
//!
//! One `Metrics` value derives the logical orientation, window/size class,
//! safe-area rect, density scale, responsive content column, adaptive grid,
//! navigation policy (bottom bar vs rail), modal width and input touch target
//! from the compositor output (pixels, millimetres, rotation, insets). A
//! second layer models the UI frame loop: VSync deadline, touch latency,
//! overlay/background queue pressure and throttling.
//!
//! Pure integer `no_std`: no allocator, float, thread or libc. This is the
//! Rust counterpart of `include/qeaf_responsive.h` in the same .vqe package.

/// Logical DPI baseline (mdpi).
pub const DPI_BASE: i32 = 160;
pub const COMPACT_MAX: i32 = 599;
pub const MEDIUM_MAX: i32 = 839;
pub const SHORT_MAX: i32 = 479;

pub const TOUCH_DP: i32 = 48;
pub const MOUSE_DP: i32 = 32;
pub const KEY_DP: i32 = 24;
pub const PAD_DP: i32 = 32;

pub const CONTENT_MAX_DP: i32 = 840;
pub const MODAL_MEDIUM_DP: i32 = 560;
pub const MODAL_EXPANDED_DP: i32 = 640;
pub const NAV_BAR_DP: i32 = 56;
pub const NAV_RAIL_DP: i32 = 80;

pub const PORTRAIT: u8 = 0;
pub const LANDSCAPE: u8 = 1;
pub const SQUARE: u8 = 2;

pub const COMPACT: u8 = 0;
pub const MEDIUM: u8 = 1;
pub const EXPANDED: u8 = 2;

pub const SHORT: u8 = 0;
pub const TALL: u8 = 1;

pub const INPUT_TOUCH: u8 = 0;
pub const INPUT_MOUSE: u8 = 1;
pub const INPUT_KEYBOARD: u8 = 2;
pub const INPUT_GAMEPAD: u8 = 3;

pub const CHANGED_SIZE: u32 = 1;
pub const CHANGED_ORIENTATION: u32 = 2;
pub const CHANGED_DENSITY: u32 = 4;
pub const CHANGED_INSETS: u32 = 8;
pub const CHANGED_INPUT: u32 = 16;
pub const CHANGED_CLASS: u32 = 32;

pub const PRIO_BACKGROUND: u8 = 0;
pub const PRIO_NORMAL: u8 = 1;
pub const PRIO_UI: u8 = 2;
pub const PRIO_OVERLAY: u8 = 3;

pub const NAV_BOTTOM: u8 = 0;
pub const NAV_RAIL: u8 = 1;

pub const ISSUE_NONE: u8 = 0;
pub const ISSUE_HARD_PX: u8 = 1;
pub const ISSUE_IME: u8 = 2;
pub const ISSUE_OVERLAY_STALL: u8 = 3;

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Insets {
    pub left: i32,
    pub top: i32,
    pub right: i32,
    pub bottom: i32,
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Output {
    pub width_px: i32,
    pub height_px: i32,
    pub physical_w_mm: i32,
    pub physical_h_mm: i32,
    pub transform: u8,
    pub input: u8,
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Config {
    pub output: Output,
    pub status: Insets,
    pub cutout: Insets,
    pub ime: Insets,
    pub gesture: Insets,
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Rect {
    pub x: i32,
    pub y: i32,
    pub w: i32,
    pub h: i32,
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Metrics {
    pub width_dp: i32,
    pub height_dp: i32,
    pub dpi: i32,
    pub scale_q8: i32,
    pub orientation: u8,
    pub window_class: u8,
    pub size_class: u8,
    pub input: u8,
    pub insets: Insets,
    pub safe_x: i32,
    pub safe_y: i32,
    pub safe_w: i32,
    pub safe_h: i32,
    pub ime_dp: i32,
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct State {
    pub page: i32,
    pub scroll: i32,
    pub focused: i32,
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Grid {
    pub x: i32,
    pub y: i32,
    pub w: i32,
    pub h: i32,
    pub columns: i32,
    pub rows: i32,
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Frame {
    pub vsync_ms: u32,
    pub frame_start_ms: u32,
    pub input_ms: u32,
    pub last_latency_ms: u32,
    pub overlay_pending: u32,
    pub background_pending: u32,
    pub ui_priority: u8,
    pub dropped: u8,
}

pub struct Issue {
    pub symptom: &'static str,
    pub cause: &'static str,
    pub fix: &'static str,
}

pub const ISSUES: [Issue; 3] = [
    Issue {
        symptom: "Rotated screen clips buttons or the hit-test is offset",
        cause: "hard-coded px or a missing output_transform",
        fix: "recompute logical_rect and safe insets on one LayoutMetrics",
    },
    Issue {
        symptom: "The IME hides the input field",
        cause: "ime_inset is not applied to the window/overlay",
        fix: "shrink or offset the viewport by the IME height and keep the action bar on its edge",
    },
    Issue {
        symptom: "Overlay swipe stutters under load",
        cause: "render/IPC share one queue with background work",
        fix: "separate the overlay queue and throttle progress updates",
    },
];

pub fn issue(id: u8) -> Option<&'static Issue> {
    match id {
        1 | 2 | 3 => ISSUES.get((id - 1) as usize),
        _ => None,
    }
}

pub fn clamp(value: i32, low: i32, high: i32) -> i32 {
    if value < low { low } else if value > high { high } else { value }
}

pub fn dpi(px: i32, mm: i32) -> i32 {
    if px <= 0 || mm <= 0 {
        return DPI_BASE;
    }
    let v = (((px as i64) * 254 + (mm as i64) * 5) / ((mm as i64) * 10)) as i32;
    clamp(v, 72, 640)
}

pub fn oriented(output: &Output) -> (i32, i32, i32, i32) {
    let swap = (output.transform & 1) != 0;
    if swap {
        (output.height_px, output.width_px, output.physical_h_mm, output.physical_w_mm)
    } else {
        (output.width_px, output.height_px, output.physical_w_mm, output.physical_h_mm)
    }
}

pub fn orientation(width_dp: i32, height_dp: i32) -> u8 {
    if width_dp <= 0 || height_dp <= 0 {
        return PORTRAIT;
    }
    let longer = width_dp.max(height_dp);
    let diff = (width_dp - height_dp).abs();
    if (diff as i64) * 100 <= longer as i64 {
        return SQUARE;
    }
    if width_dp > height_dp { LANDSCAPE } else { PORTRAIT }
}

pub fn window_class(width_dp: i32) -> u8 {
    if width_dp <= COMPACT_MAX { COMPACT } else if width_dp <= MEDIUM_MAX { MEDIUM } else { EXPANDED }
}

pub fn size_class(height_dp: i32) -> u8 {
    if height_dp <= SHORT_MAX { SHORT } else { TALL }
}

pub fn orientation_name(orientation: u8) -> &'static str {
    match orientation {
        LANDSCAPE => "landscape",
        SQUARE => "square",
        _ => "portrait",
    }
}

pub fn window_class_name(class: u8) -> &'static str {
    match class {
        MEDIUM => "medium",
        EXPANDED => "expanded",
        _ => "compact",
    }
}

pub fn input_name(input: u8) -> &'static str {
    match input {
        INPUT_MOUSE => "mouse",
        INPUT_KEYBOARD => "keyboard",
        INPUT_GAMEPAD => "gamepad",
        _ => "touch",
    }
}

pub fn priority_name(priority: u8) -> &'static str {
    match priority {
        PRIO_OVERLAY => "overlay",
        PRIO_UI => "ui",
        PRIO_NORMAL => "normal",
        _ => "background",
    }
}

pub fn px_to_dp(px: i32, scale_q8: i32) -> i32 {
    if scale_q8 <= 0 {
        return px;
    }
    ((px as i64) * 256 / (scale_q8 as i64)) as i32
}

pub fn dp_to_px(dp: i32, scale_q8: i32) -> i32 {
    if scale_q8 <= 0 {
        return dp;
    }
    ((dp as i64) * (scale_q8 as i64) / 256) as i32
}

pub fn update(config: &Config) -> Metrics {
    let (width_px, height_px, width_mm, height_mm) = oriented(&config.output);
    let dpi_v = dpi(width_px, width_mm);
    let mut scale_q8 = dpi_v * 256 / DPI_BASE;
    if scale_q8 < 64 {
        scale_q8 = 64;
    }
    let width_dp = px_to_dp(width_px, scale_q8);
    let height_dp = px_to_dp(height_px, scale_q8);
    let sets = [&config.status, &config.cutout, &config.ime, &config.gesture];
    let mut left = 0;
    let mut top = 0;
    let mut right = 0;
    let mut bottom = 0;
    for s in sets.iter() {
        left = left.max(s.left);
        top = top.max(s.top);
        right = right.max(s.right);
        bottom = bottom.max(s.bottom);
    }
    let insets = Insets {
        left: px_to_dp(left, scale_q8),
        top: px_to_dp(top, scale_q8),
        right: px_to_dp(right, scale_q8),
        bottom: px_to_dp(bottom, scale_q8),
    };
    let mut safe_w = width_dp - insets.left - insets.right;
    let mut safe_h = height_dp - insets.top - insets.bottom;
    if safe_w < 0 { safe_w = 0; }
    if safe_h < 0 { safe_h = 0; }
    let ime_max = config.ime.left.max(config.ime.right).max(config.ime.top).max(config.ime.bottom);
    Metrics {
        width_dp,
        height_dp,
        dpi: dpi_v,
        scale_q8,
        orientation: orientation(width_dp, height_dp),
        window_class: window_class(width_dp),
        size_class: size_class(height_dp),
        input: config.output.input,
        insets,
        safe_x: insets.left,
        safe_y: insets.top,
        safe_w,
        safe_h,
        ime_dp: px_to_dp(ime_max, scale_q8),
    }
}

pub fn safe_rect(m: Option<&Metrics>) -> Rect {
    match m {
        Some(v) => Rect { x: v.safe_x, y: v.safe_y, w: v.safe_w, h: v.safe_h },
        None => Rect { x: 0, y: 0, w: 0, h: 0 },
    }
}

pub fn gutter_dp(class: u8) -> i32 {
    match class {
        EXPANDED => 32,
        MEDIUM => 24,
        _ => 16,
    }
}

pub fn content_rect(m: Option<&Metrics>, max_width_dp: i32) -> Rect {
    let safe = safe_rect(m);
    let mut max_w = if max_width_dp > 0 { max_width_dp } else { CONTENT_MAX_DP };
    if max_w > safe.w { max_w = safe.w; }
    if max_w < 0 { max_w = 0; }
    Rect { x: safe.x + (safe.w - max_w) / 2, y: safe.y, w: max_w, h: safe.h }
}

pub fn modal_width_dp(m: Option<&Metrics>) -> i32 {
    let v = match m {
        Some(x) => x,
        None => return 0,
    };
    match v.window_class {
        EXPANDED => {
            let limit = v.safe_w - 64;
            let w = MODAL_EXPANDED_DP.min(limit);
            if w > 0 { w } else { v.safe_w }
        }
        MEDIUM => {
            let limit = v.safe_w - 48;
            let w = MODAL_MEDIUM_DP.min(limit);
            if w > 0 { w } else { v.safe_w }
        }
        _ => {
            let w = v.safe_w - 32;
            if w > 0 { w } else { v.safe_w }
        }
    }
}

pub fn dialog_rect(m: Option<&Metrics>, height_dp: i32) -> Rect {
    let safe = safe_rect(m);
    let w = modal_width_dp(m);
    let h = height_dp.min(safe.h).max(0);
    Rect { x: safe.x + (safe.w - w) / 2, y: safe.y + (safe.h - h) / 2, w, h }
}

pub fn nav_mode(m: Option<&Metrics>) -> u8 {
    match m {
        Some(v) if v.window_class == COMPACT => NAV_BOTTOM,
        _ => NAV_RAIL,
    }
}

pub fn nav_mode_name(mode: u8) -> &'static str {
    if mode == NAV_RAIL { "rail" } else { "bottom" }
}

pub fn nav_bar_height_dp() -> i32 {
    NAV_BAR_DP
}

pub fn nav_rail_width_dp() -> i32 {
    NAV_RAIL_DP
}

pub fn ime_inset_dp(m: Option<&Metrics>) -> i32 {
    match m {
        Some(v) => v.ime_dp,
        None => 0,
    }
}

pub fn ime_visible(m: Option<&Metrics>) -> bool {
    ime_inset_dp(m) > 0
}

pub fn touch_target_dp(input: u8) -> i32 {
    match input {
        INPUT_MOUSE => MOUSE_DP,
        INPUT_KEYBOARD => KEY_DP,
        INPUT_GAMEPAD => PAD_DP,
        _ => TOUCH_DP,
    }
}

pub fn hit_slop_dp(input: u8) -> i32 {
    match input {
        INPUT_TOUCH => 8,
        INPUT_MOUSE => 4,
        _ => 0,
    }
}

pub fn columns(m: Option<&Metrics>, min_item_dp: i32, gap_dp: i32) -> i32 {
    let v = match m {
        Some(x) if min_item_dp > 0 => x,
        _ => return 1,
    };
    let gap = if gap_dp < 0 { 0 } else { gap_dp };
    let denom = min_item_dp.saturating_add(gap);
    if denom <= 0 {
        return 1;
    }
    let mut cols = v.safe_w.saturating_add(gap) / denom;
    if cols < 1 { cols = 1; }
    if cols > 8 { cols = 8; }
    cols
}

pub fn cell_w(m: Option<&Metrics>, cols: i32, gap_dp: i32) -> i32 {
    let v = match m {
        Some(x) => x,
        None => return 0,
    };
    let c = cols.max(1).min(8);
    let gap = if gap_dp < 0 { 0 } else { gap_dp };
    let width = v.safe_w.saturating_sub(gap.saturating_mul(c - 1)) / c;
    if width > 0 { width } else { 0 }
}

pub fn grid(
    m: Option<&Metrics>,
    item_count: i32,
    min_item_dp: i32,
    gap_dp: i32,
    item_h_dp: i32,
    origin_y_dp: i32,
) -> Grid {
    let zero = Grid::default();
    let v = match m {
        Some(x) if item_count > 0 => x,
        _ => return zero,
    };
    let cols = columns(Some(v), min_item_dp, gap_dp).max(1).min(8);
    let rows = (item_count.saturating_add(cols - 1)) / cols;
    Grid {
        x: v.safe_x,
        y: v.safe_y + origin_y_dp,
        w: v.safe_w,
        h: rows.saturating_mul(item_h_dp) +
           if rows > 0 { (rows - 1).saturating_mul(gap_dp.max(0)) } else { 0 },
        columns: cols,
        rows,
    }
}

pub fn grid_cell(
    m: Option<&Metrics>,
    index: i32,
    item_count: i32,
    min_item_dp: i32,
    gap_dp: i32,
    item_h_dp: i32,
    origin_y_dp: i32,
) -> Rect {
    let zero = Rect { x: 0, y: 0, w: 0, h: 0 };
    let v = match m {
        Some(x) if index >= 0 && index < item_count && min_item_dp > 0 && item_h_dp > 0 => x,
        _ => return zero,
    };
    let cols = columns(Some(v), min_item_dp, gap_dp).max(1).min(8);
    let cw = cell_w(Some(v), cols, gap_dp);
    if cols <= 0 || cw <= 0 {
        return zero;
    }
    let col = index % cols;
    let row = index / cols;
    Rect {
        x: v.safe_x + col * (cw + gap_dp.max(0)),
        y: v.safe_y + origin_y_dp + row * (item_h_dp + gap_dp.max(0)),
        w: cw,
        h: item_h_dp,
    }
}

pub fn diff(before: &Metrics, after: &Metrics) -> u32 {
    let mut changed = 0;
    if before.width_dp != after.width_dp || before.height_dp != after.height_dp {
        changed |= CHANGED_SIZE;
    }
    if before.orientation != after.orientation {
        changed |= CHANGED_ORIENTATION;
    }
    if before.dpi != after.dpi || before.scale_q8 != after.scale_q8 {
        changed |= CHANGED_DENSITY;
    }
    if before.safe_x != after.safe_x || before.safe_y != after.safe_y ||
       before.safe_w != after.safe_w || before.safe_h != after.safe_h {
        changed |= CHANGED_INSETS;
    }
    if before.input != after.input {
        changed |= CHANGED_INPUT;
    }
    if before.window_class != after.window_class || before.size_class != after.size_class {
        changed |= CHANGED_CLASS;
    }
    changed
}

pub fn reflow(before: &Metrics, after: &Metrics, _state: &mut State) -> u32 {
    diff(before, after)
}

pub fn frame_init(vsync_ms: u32, ui_priority: u8) -> Frame {
    Frame {
        vsync_ms: if vsync_ms == 0 { 16 } else { vsync_ms },
        ui_priority,
        ..Frame::default()
    }
}

pub fn frame_begin(frame: &mut Frame, now_ms: u32) {
    if frame.frame_start_ms != 0 && now_ms.wrapping_sub(frame.frame_start_ms) > frame.vsync_ms {
        frame.dropped = frame.dropped.wrapping_add(1);
    }
    frame.frame_start_ms = now_ms;
}

pub fn frame_input(frame: &mut Frame, now_ms: u32) {
    frame.input_ms = now_ms;
}

pub fn frame_latency(frame: &mut Frame, now_ms: u32) -> u32 {
    if frame.input_ms == 0 {
        return 0;
    }
    frame.last_latency_ms = now_ms.wrapping_sub(frame.input_ms);
    frame.last_latency_ms
}

pub fn frame_overdue(frame: &Frame, now_ms: u32) -> bool {
    frame.frame_start_ms != 0 && now_ms.wrapping_sub(frame.frame_start_ms) > frame.vsync_ms
}

pub fn should_throttle(frame: &Frame) -> bool {
    frame.overlay_pending > 2 || frame.background_pending > 8
}

pub fn next_deadline(frame: &Frame) -> u32 {
    frame.frame_start_ms.wrapping_add(frame.vsync_ms)
}
