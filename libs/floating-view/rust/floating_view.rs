//! `floating_view` - Rust port of FloatingViewAIX.
//!
//! Original: <https://github.com/jarlisson2/FloatingViewAIX> (MIT), a Java
//! extension for MIT App Inventor 2 that moves a visible component into an
//! Android overlay window (`WindowManager`, SYSTEM_ALERT_WINDOW), draggable
//! and clickable, with position get/set, focus request/lose, restore and an
//! overlap helper (child placed into a parent by gravity + margins).
//!
//! QEAF has no window manager and no cross-app overlay: an app owns its
//! canvas. The port keeps the behaviour model on that canvas:
//!
//! | Original (Android) | Port (QEAF) |
//! | --- | --- |
//! | overlay window + permission | `permission` flag the app supplies |
//! | `SetupView`, `ShowFloatingView`, `DismissViewFloating`, `RestoreFloatingView` | `setup`, `show`, `dismiss`, `restore` |
//! | drag via `OnTouchListener` (5 px threshold, single pointer) | [`touch`] state machine |
//! | `PositionMoved`, `ClickView` events | [`Event`] queue polled with [`next_event`] |
//! | `RequestFocusFloatingView`, `LoseFocusFloatingView` | `request_focus`, `lose_focus` |
//! | `OverlapView` gravity 0..8 + margins | [`overlap`] with [`Gravity`] |
//! | `GetPositionX/Y`, `SetPosition` | `position`, `set_position` |
//!
//! Not mapped: the real Android window, the system settings intent and the
//! REPL flag. No allocator, no OS calls: copy into a project as
//! `src/floating_view.rs` (`mod floating_view;`).

#![allow(dead_code)]

pub const MAX_EVENTS: usize = 16;
/// Pixels a touch must travel before it counts as a drag (same as the original).
pub const DRAG_THRESHOLD: i32 = 5;

#[derive(Clone, Copy, PartialEq, Eq, Default, Debug)]
pub struct Point {
    pub x: i32,
    pub y: i32,
}

#[derive(Clone, Copy, PartialEq, Eq, Default, Debug)]
pub struct Rect {
    pub x: i32,
    pub y: i32,
    pub w: i32,
    pub h: i32,
}

impl Rect {
    pub fn contains(&self, point: Point) -> bool {
        point.x >= self.x && point.x < self.x + self.w
            && point.y >= self.y && point.y < self.y + self.h
    }
}

#[derive(Clone, Copy, PartialEq, Eq, Default, Debug)]
pub struct Margins {
    pub left: i32,
    pub top: i32,
    pub right: i32,
    pub bottom: i32,
}

impl Margins {
    pub fn new(left: i32, top: i32, right: i32, bottom: i32) -> Self {
        Self { left, top, right, bottom }
    }

    /// `[left, top, right, bottom]`, missing entries are 0 (the YailList
    /// contract of the original `OverlapView`).
    pub fn from_list(values: &[i32]) -> Self {
        let get = |index: usize| values.get(index).copied().unwrap_or(0);
        Self::new(get(0), get(1), get(2), get(3))
    }
}

/// The nine positions supported by the original `OverlapView` block.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Gravity {
    TopLeft = 0,
    TopCenter = 1,
    TopRight = 2,
    CenterLeft = 3,
    Center = 4,
    CenterRight = 5,
    BottomLeft = 6,
    BottomCenter = 7,
    BottomRight = 8,
}

impl Gravity {
    /// Unknown values fall back to `TopLeft` (the original leaves gravity
    /// untouched, i.e. FrameLayout's default top-left).
    pub fn from_int(value: i32) -> Self {
        match value {
            1 => Gravity::TopCenter,
            2 => Gravity::TopRight,
            3 => Gravity::CenterLeft,
            4 => Gravity::Center,
            5 => Gravity::CenterRight,
            6 => Gravity::BottomLeft,
            7 => Gravity::BottomCenter,
            8 => Gravity::BottomRight,
            _ => Gravity::TopLeft,
        }
    }

    pub fn to_int(self) -> i32 {
        self as i32
    }
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Event {
    /// The floating view moved (the original `PositionMoved`).
    PositionMoved(Point),
    /// The floating view was tapped (the original `ClickView`).
    ClickView(Point),
    /// Answer to `request_draw_overlay_permission` (no OS dialog on QEAF).
    PermissionResult(bool),
}

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum TouchPhase {
    Down,
    Move,
    Up,
    Cancel,
}

#[derive(Clone, Copy)]
pub struct Touch {
    pub phase: TouchPhase,
    pub point: Point,
    /// Number of pointers in the gesture (multi-touch never drags).
    pub pointers: u8,
}

/// Floating-layer model.
pub struct FloatingView {
    shown: bool,
    clickable: bool,
    focused: bool,
    permission: bool,
    position: Point,
    home: Point,
    size: (i32, i32),
    last: Point,
    first: Point,
    consumed_by_move: bool,
    events: [Option<Event>; MAX_EVENTS],
    head: usize,
    tail: usize,
    drags: u32,
    clicks: u32,
}

impl FloatingView {
    pub fn new() -> Self {
        Self {
            shown: false,
            clickable: false,
            focused: false,
            permission: false,
            position: Point::default(),
            home: Point::default(),
            size: (0, 0),
            last: Point::default(),
            first: Point::default(),
            consumed_by_move: false,
            events: [None; MAX_EVENTS],
            head: 0,
            tail: 0,
            drags: 0,
            clicks: 0,
        }
    }

    // ------------------------------------------------------------ lifecycle

    /// `SetupView`: prepares the floating view at `(x, y)`.
    pub fn setup(&mut self, clickable: bool, x: i32, y: i32) {
        self.dismiss();
        self.clickable = clickable;
        self.position = Point { x, y };
        self.home = self.position;
        self.last = self.position;
        self.first = self.position;
    }

    /// Size of the floating widget, used by `bounds` and `overlap`.
    pub fn set_size(&mut self, width: i32, height: i32) {
        self.size = (width.max(0), height.max(0));
    }

    /// `ShowFloatingView`: shows only when the overlay permission is granted
    /// (returns whether it is now shown).
    pub fn show(&mut self) -> bool {
        if !self.check_draw_overlay_permission() {
            return false;
        }
        self.shown = true;
        true
    }

    /// `DismissViewFloating`.
    pub fn dismiss(&mut self) {
        self.shown = false;
    }

    /// `RestoreFloatingView`: puts the view back where it was before it
    /// floated and stops floating.
    pub fn restore(&mut self) -> bool {
        if !self.shown && self.position == self.home {
            return false;
        }
        self.shown = false;
        self.position = self.home;
        self.focused = false;
        true
    }

    /// `onDestroy`: always safe to call.
    pub fn close(&mut self) {
        self.shown = false;
        self.focused = false;
    }

    // ------------------------------------------------------------ state

    pub fn is_visible(&self) -> bool {
        self.shown
    }

    pub fn position(&self) -> Point {
        self.position
    }

    /// `SetPosition`: moves and fires `PositionMoved` when shown.
    pub fn set_position(&mut self, x: i32, y: i32) {
        self.position = Point { x, y };
        if self.shown {
            self.push(Event::PositionMoved(self.position));
        }
    }

    pub fn clickable(&self) -> bool {
        self.clickable
    }

    pub fn set_clickable(&mut self, clickable: bool) {
        self.clickable = clickable;
    }

    pub fn bounds(&self) -> Rect {
        Rect { x: self.position.x, y: self.position.y, w: self.size.0, h: self.size.1 }
    }

    /// Number of drags that actually moved the view (for tests/telemetry).
    pub fn drag_count(&self) -> u32 {
        self.drags
    }

    pub fn click_count(&self) -> u32 {
        self.clicks
    }

    // ------------------------------------------------------------ focus

    /// `RequestFocusFloatingView`: only meaningful while shown.
    pub fn request_focus(&mut self) -> bool {
        if !self.shown {
            return false;
        }
        self.focused = true;
        true
    }

    /// `LoseFocusFloatingView`.
    pub fn lose_focus(&mut self) -> bool {
        if !self.shown {
            return false;
        }
        self.focused = false;
        true
    }

    pub fn has_focus(&self) -> bool {
        self.focused
    }

    // ------------------------------------------------------- permission

    /// On QEAF there is no SYSTEM_ALERT_WINDOW: the app decides (for example
    /// from its own settings screen) and stores the answer here.
    pub fn set_permission(&mut self, allowed: bool) {
        self.permission = allowed;
    }

    /// `CheckDrawOverlayPermission`.
    pub fn check_draw_overlay_permission(&self) -> bool {
        self.permission
    }

    /// `RequestDrawOverlayPermission`: no OS intent exists on QEAF, so this
    /// emits `PermissionResult` with the current flag (the app can show its
    /// own confirmation UI when it sees `false`).
    pub fn request_draw_overlay_permission(&mut self) {
        self.push(Event::PermissionResult(self.permission));
    }

    // ----------------------------------------------------------- overlap

    /// `OverlapView`: places a `w`x`h` child inside `parent` using `gravity`
    /// and CSS-style margins. FrameLayout margin arithmetic is approximated
    /// by centring margins: left/right (top/bottom) shift the centred child
    /// by half their difference.
    pub fn overlap(&self, parent: Rect, w: i32, h: i32, margins: Margins,
                   gravity: Gravity) -> Rect {
        let horizontal = match gravity {
            Gravity::TopLeft | Gravity::CenterLeft | Gravity::BottomLeft =>
                parent.x + margins.left,
            Gravity::TopCenter | Gravity::Center | Gravity::BottomCenter =>
                parent.x + (parent.w - w) / 2 + (margins.left - margins.right) / 2,
            _ => parent.x + parent.w - w - margins.right,
        };
        let vertical = match gravity {
            Gravity::TopLeft | Gravity::TopCenter | Gravity::TopRight =>
                parent.y + margins.top,
            Gravity::CenterLeft | Gravity::Center | Gravity::CenterRight =>
                parent.y + (parent.h - h) / 2 + (margins.top - margins.bottom) / 2,
            _ => parent.y + parent.h - h - margins.bottom,
        };
        Rect { x: horizontal, y: vertical, w, h }
    }

    // ------------------------------------------------------------ touch

    /// Feeds one touch event; returns whether the gesture was consumed.
    ///
    /// Same rules as the original `OnTouchListener`: a movement of at least
    /// `DRAG_THRESHOLD` px with a single pointer drags the view, multi-touch
    /// never drags, and a release without dragging clicks when clickable.
    pub fn touch(&mut self, touch: Touch) -> bool {
        if !self.shown {
            return false;
        }
        match touch.phase {
            TouchPhase::Down => {
                self.last = touch.point;
                self.first = touch.point;
                self.consumed_by_move = !self.clickable;
            }
            TouchPhase::Move => {
                let total_x = self.last.x - self.first.x;
                let total_y = self.last.y - self.first.y;
                let delta_x = touch.point.x - self.last.x;
                let delta_y = touch.point.y - self.last.y;
                self.last = touch.point;
                if total_x.abs() >= DRAG_THRESHOLD || total_y.abs() >= DRAG_THRESHOLD {
                    if touch.pointers == 1 {
                        self.position.x += delta_x;
                        self.position.y += delta_y;
                        self.consumed_by_move = true;
                        self.drags += 1;
                        self.push(Event::PositionMoved(self.position));
                    } else {
                        self.consumed_by_move = false;
                    }
                } else {
                    self.consumed_by_move = false;
                }
            }
            TouchPhase::Up => {
                if self.clickable && !self.consumed_by_move {
                    self.clicks += 1;
                    self.push(Event::ClickView(self.position));
                }
                self.consumed_by_move = !self.clickable;
            }
            TouchPhase::Cancel => {
                self.consumed_by_move = false;
            }
        }
        self.consumed_by_move
    }

    // ------------------------------------------------------------ events

    fn push(&mut self, event: Event) {
        let next = (self.head + 1) % MAX_EVENTS;
        if next == self.tail {
            self.tail = (self.tail + 1) % MAX_EVENTS; // drop the oldest
        }
        self.events[self.head] = Some(event);
        self.head = next;
    }

    pub fn next_event(&mut self) -> Option<Event> {
        let event = self.events[self.tail];
        if event.is_some() {
            self.events[self.tail] = None;
            self.tail = (self.tail + 1) % MAX_EVENTS;
        }
        event
    }
}

impl Default for FloatingView {
    fn default() -> Self {
        Self::new()
    }
}
