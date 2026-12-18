//! Popup Notify - a Material-style pop-up notification showcase for QEAPP
//! ABI v7.
//!
//! The notification engine lives in `popup_notify.rs` (the Rust half of the
//! `org.vqeafengine.popup-notify` .vqe package); this file is only the demo
//! screen. Typography is real Roboto from Google Fonts (OFL 1.1) baked into
//! `popup_font_data.rs` by `tools/gen_font.py` - no pixel/bitmap UI font.
//! ABI v7 is required for `on_tick` (slide/countdown) and `now_ms`.

#![cfg_attr(not(qeapp_combined_crate), no_std)]

#[cfg(qeapp_combined_crate)]
use crate::qeapp as qeapp_sdk;

#[cfg(not(qeapp_combined_crate))]
extern crate qeapp_sdk;

mod popup_font;
mod popup_font_data;
mod popup_notify;

use popup_notify::{
    blend, palette, Config, Gfx, Kind, NoticeCenter, Placement, CANVAS_H, CANVAS_W,
};
use qeapp_sdk::prelude::*;

#[cfg(not(qeapp_combined_crate))]
#[panic_handler]
fn panic(_info: &core::panic::PanicInfo<'_>) -> ! {
    loop {}
}

const fn rect(x: i32, y: i32, w: i32, h: i32) -> Rect {
    Rect { x, y, w, h }
}

const APP_BAR_H: i32 = 112;

#[derive(Clone, Copy, PartialEq, Eq)]
enum Tone {
    Kind(Kind),
    Primary,
    Outlined,
}

#[derive(Clone, Copy)]
enum Action {
    Push(Kind),
    Sticky,
    Clear,
    TogglePlacement,
    ShowAll,
}

#[derive(Clone, Copy)]
struct Button {
    rect: Rect,
    label: &'static str,
    tone: Tone,
    action: Action,
}

const BUTTONS: [Button; 8] = [
    Button { rect: rect(32, 176, 320, 88), label: "Info", tone: Tone::Kind(Kind::Info), action: Action::Push(Kind::Info) },
    Button { rect: rect(368, 176, 320, 88), label: "Success", tone: Tone::Kind(Kind::Success), action: Action::Push(Kind::Success) },
    Button { rect: rect(32, 288, 320, 88), label: "Warning", tone: Tone::Kind(Kind::Warning), action: Action::Push(Kind::Warning) },
    Button { rect: rect(368, 288, 320, 88), label: "Error", tone: Tone::Kind(Kind::Error), action: Action::Push(Kind::Error) },
    Button { rect: rect(32, 436, 320, 88), label: "Sticky", tone: Tone::Primary, action: Action::Sticky },
    Button { rect: rect(368, 436, 320, 88), label: "Clear all", tone: Tone::Outlined, action: Action::Clear },
    Button { rect: rect(32, 548, 656, 88), label: "Toggle placement", tone: Tone::Outlined, action: Action::TogglePlacement },
    Button { rect: rect(32, 660, 656, 88), label: "Show all four", tone: Tone::Outlined, action: Action::ShowAll },
];

/// No-allocation line builder for the dynamic status rows.
const LINE_CAP: usize = 48;

struct Line {
    buf: [u8; LINE_CAP],
    len: usize,
}

impl Line {
    fn new() -> Self {
        Self { buf: [0; LINE_CAP], len: 0 }
    }

    fn append(&mut self, s: &str) {
        for b in s.bytes() {
            if self.len < LINE_CAP {
                unsafe {
                    *self.buf.get_unchecked_mut(self.len) = b;
                }
                self.len += 1;
            }
        }
    }

    fn push_str(mut self, s: &str) -> Self {
        self.append(s);
        self
    }

    fn push_u32(mut self, mut value: u32) -> Self {
        let mut digits = [0u8; 10];
        let mut n = 0usize;
        if value == 0 {
            self.append("0");
            return self;
        }
        while value > 0 && n < digits.len() {
            unsafe {
                *digits.get_unchecked_mut(n) = b'0' + (value % 10) as u8;
            }
            value /= 10;
            n += 1;
        }
        while n > 0 {
            n -= 1;
            let d = unsafe { *digits.get_unchecked(n) };
            if self.len < LINE_CAP {
                unsafe {
                    *self.buf.get_unchecked_mut(self.len) = d;
                }
                self.len += 1;
            }
        }
        self
    }

    fn as_str(&self) -> &str {
        unsafe { core::str::from_utf8_unchecked(core::slice::from_raw_parts(self.buf.as_ptr(), self.len)) }
    }
}

struct PopupApp {
    api: ApiV7,
    started: bool,
    center: NoticeCenter,
    cfg: Config,
    active: i32,
    last_ms: u64,
    last_dismissed: u32,
}

impl PopupApp {
    fn push_kind(&mut self, kind: Kind) {
        let (title, body, duration) = match kind {
            Kind::Info => ("Sync started", "3 files queued for backup.", 2800),
            Kind::Success => ("Saved", "notes.txt was written to storage.", 2800),
            Kind::Warning => ("Storage low", "Only 8% of module storage remains free.", 3400),
            Kind::Error => ("Upload failed", "Network timeout while contacting the server.", 3600),
        };
        let _ = self.center.push(kind, title, body, duration);
    }

    fn run_action(&mut self, action: Action) {
        match action {
            Action::Push(kind) => self.push_kind(kind),
            Action::Sticky => {
                let _ = self.center.push(
                    Kind::Info,
                    "Pinned",
                    "Sticky notice: tap the card to dismiss it.",
                    0,
                );
            }
            Action::Clear => self.center.dismiss_all(),
            Action::TogglePlacement => {
                let next = match self.cfg.placement {
                    Placement::Top => Placement::Bottom,
                    Placement::Bottom => Placement::Top,
                };
                self.cfg = Config::new(next);
            }
            Action::ShowAll => {
                self.center.dismiss_all();
                let _ = self.center.push(
                    Kind::Info,
                    "Backup complete",
                    "12 files were archived to the backup folder and verified in 2.4 seconds.",
                    6200,
                );
                let _ = self.center.push(Kind::Success, "Saved", "notes.txt was written to storage.", 6600);
                let _ = self.center.push(Kind::Warning, "Storage low", "Only 8% of module storage remains free.", 7000);
                let _ = self.center.push(Kind::Error, "Upload failed", "Network timeout while contacting the server.", 7400);
            }
        }
    }

    fn draw_button(&self, g: &Gfx, button: &Button, pressed: bool) {
        let r = button.rect;
        let ink;
        let fill;
        match button.tone {
            Tone::Kind(kind) => {
                ink = kind.content();
                fill = if pressed { blend(kind.container(), ink, 14, 100) } else { kind.container() };
            }
            Tone::Primary => {
                ink = palette::ON_PRIMARY;
                fill = if pressed { blend(palette::PRIMARY, ink, 14, 100) } else { palette::PRIMARY };
            }
            Tone::Outlined => {
                ink = palette::ON_SURFACE;
                fill = if pressed {
                    blend(palette::SURFACE, ink, 10, 100)
                } else {
                    palette::SURFACE
                };
                g.rect(r.x, r.y, r.w, r.h, 24, palette::OUTLINE);
                g.rect(r.x + 2, r.y + 2, r.w - 4, r.h - 4, 22, fill);
                let tw = g.text_width(button.label, 16, true);
                let tx = r.x + (r.w - tw) / 2;
                let ty = r.y + (r.h - 19) / 2;
                g.text(tx, ty, button.label, 16, true, ink, fill);
                return;
            }
        }
        g.rect(r.x, r.y, r.w, r.h, 24, fill);
        let tw = g.text_width(button.label, 16, true);
        let tx = r.x + (r.w - tw) / 2;
        let ty = r.y + (r.h - 19) / 2;
        g.text(tx, ty, button.label, 16, true, ink, fill);
    }

    fn draw(&self) {
        let g = Gfx::with_text(&self.api, popup_font::hook(&self.api));
        let surface = palette::SURFACE;
        let background = palette::BACKGROUND;
        let variant = palette::ON_VARIANT;

        g.rect(0, 0, CANVAS_W, CANVAS_H, 0, background);

        // --- app bar -----------------------------------------------------
        g.rect(0, 0, CANVAS_W, APP_BAR_H, 0, palette::PRIMARY);
        g.text(32, 24, "Popup Notify", 24, true, palette::ON_PRIMARY, palette::PRIMARY);
        g.text(32, 62, "Rust library - ABI v7", 16, false, palette::ON_PRIMARY, palette::PRIMARY);

        // --- kinds -------------------------------------------------------
        g.text(32, 140, "Notification kinds", 16, true, variant, background);
        let mut i = 0usize;
        while i < 4 {
            let b = match BUTTONS.get(i) {
                Some(b) => b,
                None => break,
            };
            self.draw_button(&g, b, self.active == i as i32);
            i += 1;
        }

        // --- lifecycle ---------------------------------------------------
        g.text(32, 400, "Lifecycle", 16, true, variant, background);
        let mut i = 4usize;
        while i < BUTTONS.len() {
            let b = match BUTTONS.get(i) {
                Some(b) => b,
                None => break,
            };
            self.draw_button(&g, b, self.active == i as i32);
            i += 1;
        }

        // --- info card ---------------------------------------------------
        unsafe {
            let _ = self.api.draw_elevation(32, 784, 656, 372, 28, 1);
        }
        g.rect(32, 784, 656, 372, 28, surface);
        g.text(56, 808, "How it works", 24, true, palette::ON_SURFACE, surface);
        let lines = [
            "Tap a kind to push a notice; it slides in from the",
            "edge, holds, counts down and slides out.",
            "Tap a notice card to dismiss it early.",
            "Sticky notices stay until dismissed; 4 live max.",
        ];
        let mut li = 0usize;
        while li < lines.len() {
            let line = match lines.get(li) {
                Some(line) => *line,
                None => break,
            };
            g.text(56, 852 + li as i32 * 28, line, 16, false, variant, surface);
            li += 1;
        }
        g.rect(56, 972, 608, 2, 1, blend(surface, variant, 30, 100));

        let placement = match self.cfg.placement {
            Placement::Top => "Placement: Top",
            Placement::Bottom => "Placement: Bottom",
        };
        g.text(56, 992, placement, 16, false, palette::ON_SURFACE, surface);
        let live = Line::new()
            .push_str("Live notices: ")
            .push_u32(self.center.len() as u32)
            .push_str(" / 4");
        g.text(56, 1024, live.as_str(), 16, false, palette::ON_SURFACE, surface);
        let dismissed = if self.last_dismissed == 0 {
            Line::new().push_str("Last dismissed: none")
        } else {
            Line::new().push_str("Last dismissed: #").push_u32(self.last_dismissed)
        };
        g.text(56, 1056, dismissed.as_str(), 16, false, palette::ON_SURFACE, surface);

        // --- footer -------------------------------------------------------
        g.text(
            32,
            1500,
            "Roboto Regular / Bold - Google Fonts (OFL 1.1)",
            16,
            false,
            variant,
            background,
        );

        // --- pop-up stack on top of the page ------------------------------
        self.center.draw(&g, &self.cfg);
    }
}

impl QeappApp for PopupApp {
    type Api = ApiV7;

    fn new(api: &ApiV7) -> Self {
        let last_ms = unsafe { api.now_ms().unwrap_or(0) };
        Self {
            api: *api,
            started: false,
            center: NoticeCenter::new(),
            cfg: Config::new(Placement::Top),
            active: -1,
            last_ms,
            last_dismissed: 0,
        }
    }

    fn start(&mut self) -> i32 {
        if self.started {
            return 0;
        }
        self.started = true;
        let _ = self.center.push(
            Kind::Info,
            "Welcome",
            "Popup Notify - tap a button to push a notice.",
            4000,
        );
        unsafe {
            let _ = self.api.log("popup-notify: start (ABI v7)");
        }
        self.draw();
        0
    }

    fn stop(&mut self) -> i32 {
        self.started = false;
        unsafe {
            let _ = self.api.log("popup-notify: stop");
        }
        0
    }

    fn on_input(&mut self, event: &InputEvent) {
        if event.kind != INPUT_TOUCH {
            return;
        }
        if event.pressed != 0 {
            let tapped = {
                let gfx = Gfx::with_text(&self.api, popup_font::hook(&self.api));
                self.center.tap(&gfx, &self.cfg, event.x, event.y)
            };
            match tapped {
                Some(id) => {
                    self.last_dismissed = id;
                    self.active = -1;
                }
                None => {
                    self.active = -1;
                    let mut i = 0usize;
                    while i < BUTTONS.len() {
                        let hit = match BUTTONS.get(i) {
                            Some(b) => {
                                event.x >= b.rect.x
                                    && event.x < b.rect.x + b.rect.w
                                    && event.y >= b.rect.y
                                    && event.y < b.rect.y + b.rect.h
                            }
                            None => false,
                        };
                        if hit {
                            self.active = i as i32;
                            let action = match BUTTONS.get(i) {
                                Some(b) => b.action,
                                None => break,
                            };
                            self.run_action(action);
                            break;
                        }
                        i += 1;
                    }
                }
            }
        } else {
            self.active = -1;
        }
        self.draw();
    }

    fn on_tick(&mut self, now_ms: u64, _dt_ms: u32) -> i32 {
        let dt = now_ms.saturating_sub(self.last_ms).min(64) as u32;
        self.last_ms = now_ms;
        if dt > 0 {
            self.center.tick(dt);
        }
        self.draw();
        0
    }
}

qeapp_sdk::qeapp_app!(PopupApp);
