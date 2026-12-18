//! Button Effects - a Material 3 button-effects showcase for QEAPP ABI v7.
//!
//! The effect engine lives in `effects.rs`; this file is only the demo screen:
//! it lays out a handful of buttons, routes touch events into `ButtonFx` and
//! repaints the whole 720x1560 canvas every frame. ABI v7 is required for
//! `on_tick`, which drives the water-drop animation.

#![cfg_attr(not(qeapp_combined_crate), no_std)]

#[cfg(qeapp_combined_crate)]
use crate::qeapp as qeapp_sdk;

#[cfg(not(qeapp_combined_crate))]
extern crate qeapp_sdk;

mod effects;

use effects::{
    draw_button, palette, ButtonFx, Drop, DropKind, Gfx, Rect, Style, CANVAS_H, CANVAS_W,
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

const APP_BAR_H: i32 = 160;
const HERO_CARD: Rect = rect(32, 190, 656, 300);
const HERO_BTN: Rect = rect(64, 320, 592, 96);
const GRID: [Rect; 4] = [
    rect(32, 566, 320, 88),
    rect(368, 566, 320, 88),
    rect(32, 666, 320, 88),
    rect(368, 666, 320, 88),
];
const TOGGLE_BTN: Rect = rect(32, 778, 656, 88);
const TILE_W: i32 = 208;
const TILE_H: i32 = 196;
const TILES: [Rect; 6] = [
    rect(32, 944, TILE_W, TILE_H),
    rect(256, 944, TILE_W, TILE_H),
    rect(480, 944, TILE_W, TILE_H),
    rect(32, 1160, TILE_W, TILE_H),
    rect(256, 1160, TILE_W, TILE_H),
    rect(480, 1160, TILE_W, TILE_H),
];

const BTN_HERO: usize = 0;
const BTN_FILLED: usize = 1;
const BTN_TONAL: usize = 2;
const BTN_OUTLINED: usize = 3;
const BTN_TEXT: usize = 4;
const BTN_TOGGLE: usize = 5;
const BTN_COUNT: usize = 6;

/// Auto-demo cadence for the hero button (only advances while ticks run).
const DEMO_PERIOD_MS: u32 = 1500;

struct EffectsApp {
    api: ApiV7,
    started: bool,
    buttons: [ButtonFx; BTN_COUNT],
    active: Option<usize>,
    toggle_on: bool,
    last_ms: u64,
    demo_ms: u32,
    demo_step: u32,
}

impl EffectsApp {
    /// Advances every animation to `now_ms` since the previous frame.
    fn advance_to(&mut self, now_ms: u64) {
        let dt = now_ms.saturating_sub(self.last_ms).min(64) as u32;
        self.last_ms = now_ms;
        if dt == 0 {
            return;
        }
        for button in &mut self.buttons {
            button.tick(dt);
        }
        if !self.buttons[BTN_HERO].pressed {
            self.demo_ms = self.demo_ms.saturating_add(dt);
            if self.demo_ms >= DEMO_PERIOD_MS {
                self.demo_ms = 0;
                // Cycle the drop origin so the demo does not look stamped.
                let (x, y) = match self.demo_step % 3 {
                    1 => (432, 368),
                    2 => (296, 368),
                    _ => (160, 368),
                };
                self.demo_step = self.demo_step.wrapping_add(1);
                self.buttons[BTN_HERO].push_drop(Drop::new(DropKind::Ripple, x, y));
            }
        }
    }

    fn draw(&self) {
        let g = Gfx::new(&self.api);
        let surface = palette::SURFACE;
        let background = palette::BACKGROUND;

        g.rect(0, 0, CANVAS_W, CANVAS_H, 0, background);

        // --- app bar ---------------------------------------------------
        g.rect(0, 0, CANVAS_W, APP_BAR_H, 0, palette::PRIMARY);
        g.text(32, 32, "Button Effects", 40, true, palette::ON_PRIMARY, palette::PRIMARY);
        g.text(
            32,
            96,
            "Material 3 water-drop library",
            16,
            false,
            palette::ON_PRIMARY,
            palette::PRIMARY,
        );

        // --- hero card -------------------------------------------------
        unsafe {
            let _ = self
                .api
                .draw_elevation(HERO_CARD.x, HERO_CARD.y, HERO_CARD.w, HERO_CARD.h, 28, 1);
        }
        g.rect(HERO_CARD.x, HERO_CARD.y, HERO_CARD.w, HERO_CARD.h, 28, surface);
        g.text(64, 218, "Water drop", 24, true, palette::ON_SURFACE, surface);
        g.text(
            64,
            254,
            "Ripple on press, splash on release",
            16,
            false,
            palette::ON_VARIANT,
            surface,
        );
        draw_button(&g, &self.buttons[BTN_HERO], Style::Filled, "TAP ME", 32, surface);
        g.text(
            64,
            444,
            "520 ms drop | 420 ms splash",
            16,
            false,
            palette::ON_VARIANT,
            surface,
        );

        // --- button styles --------------------------------------------
        g.text(32, 522, "Button styles", 24, true, palette::ON_SURFACE, background);
        draw_button(&g, &self.buttons[BTN_FILLED], Style::Filled, "Filled", 24, background);
        draw_button(&g, &self.buttons[BTN_TONAL], Style::Tonal, "Tonal", 24, background);
        draw_button(&g, &self.buttons[BTN_OUTLINED], Style::Outlined, "Outlined", 24, background);
        draw_button(&g, &self.buttons[BTN_TEXT], Style::Text, "Text", 24, background);

        // --- toggle ----------------------------------------------------
        let toggle_style = if self.toggle_on { Style::Filled } else { Style::Outlined };
        let toggle_label = if self.toggle_on { "Toggle: ON" } else { "Toggle: OFF" };
        draw_button(&g, &self.buttons[BTN_TOGGLE], toggle_style, toggle_label, 24, background);

        // --- effect gallery -------------------------------------------
        g.text(32, 900, "Effect gallery", 24, true, palette::ON_SURFACE, background);
        let previews: [(&str, Preview); 6] = [
            ("Ripple 25%", Preview::Ripple(130)),
            ("Ripple 60%", Preview::Ripple(312)),
            ("Ripple 90%", Preview::Ripple(468)),
            ("Splash", Preview::Splash(180)),
            ("Hover 8%", Preview::Hover),
            ("Pressed 12%", Preview::Pressed),
        ];
        for (tile, (caption, preview)) in TILES.iter().zip(previews.iter()) {
            g.rect(tile.x, tile.y, tile.w, tile.h, 20, palette::SURFACE_VARIANT);
            let fx = preview.build(*tile);
            draw_button(&g, &fx, preview.style(), "", 24, palette::SURFACE_VARIANT);
            g.text(
                tile.x + 16,
                tile.y + 112,
                caption,
                16,
                false,
                palette::ON_VARIANT,
                palette::SURFACE_VARIANT,
            );
        }

        // --- footer ----------------------------------------------------
        let hint = "Touch a button to play the drop";
        let width = g.text_width(hint, 16);
        g.text(
            (CANVAS_W - width) / 2,
            1400,
            hint,
            16,
            false,
            palette::ON_VARIANT,
            background,
        );
    }
}

/// Frozen animation phases used by the gallery tiles.
enum Preview {
    Ripple(u32),
    Splash(u32),
    Hover,
    Pressed,
}

impl Preview {
    /// Hover and pressed read best on the outlined style: the state layer
    /// then shows as a tint instead of hiding inside a filled container.
    fn style(&self) -> Style {
        match self {
            Preview::Hover | Preview::Pressed => Style::Outlined,
            _ => Style::Filled,
        }
    }

    fn build(&self, tile: Rect) -> ButtonFx {
        let r = Rect { x: tile.x + 16, y: tile.y + 16, w: TILE_W - 32, h: 64 };
        let mut fx = ButtonFx::new(r);
        match *self {
            Preview::Ripple(age) => {
                fx.push_drop(Drop::new(DropKind::Ripple, r.x + r.w / 2, r.y + r.h / 2).with_age(age));
            }
            Preview::Splash(age) => {
                fx.push_drop(Drop::new(DropKind::Splash, r.x + r.w / 2, r.y + r.h / 2).with_age(age));
            }
            Preview::Hover => fx.hovered = true,
            Preview::Pressed => fx.pressed = true,
        }
        fx.settle();
        fx
    }
}

impl QeappApp for EffectsApp {
    type Api = ApiV7;

    fn new(api: &ApiV7) -> Self {
        let mut buttons = [ButtonFx::new(HERO_BTN); BTN_COUNT];
        buttons[BTN_FILLED] = ButtonFx::new(GRID[0]);
        buttons[BTN_TONAL] = ButtonFx::new(GRID[1]);
        buttons[BTN_OUTLINED] = ButtonFx::new(GRID[2]);
        buttons[BTN_TEXT] = ButtonFx::new(GRID[3]);
        buttons[BTN_TOGGLE] = ButtonFx::new(TOGGLE_BTN);
        let last_ms = unsafe { api.now_ms().unwrap_or(0) };
        Self {
            api: *api,
            started: false,
            buttons,
            active: None,
            toggle_on: false,
            last_ms,
            demo_ms: 0,
            demo_step: 0,
        }
    }

    fn start(&mut self) -> i32 {
        if self.started {
            return 0;
        }
        self.started = true;
        unsafe {
            let _ = self.api.log("button-effects: start (ABI v7)");
        }
        self.draw();
        0
    }

    fn stop(&mut self) -> i32 {
        self.started = false;
        unsafe {
            let _ = self.api.log("button-effects: stop");
        }
        0
    }

    fn on_input(&mut self, event: &InputEvent) {
        if event.kind != INPUT_TOUCH {
            return;
        }
        let now = unsafe { self.api.now_ms().unwrap_or(self.last_ms) };
        self.advance_to(now);

        if event.pressed != 0 {
            // Finger down: at most one button is pressed at a time.
            self.active = None;
            for button in &mut self.buttons {
                button.clear_hover();
            }
            for (index, button) in self.buttons.iter_mut().enumerate() {
                if button.hit(event.x, event.y) {
                    button.down(event.x, event.y);
                    self.active = Some(index);
                    break;
                }
            }
        } else {
            let released = self.active.take();
            let clicked = match released {
                Some(index) => match self.buttons.get_mut(index) {
                    Some(button) => button.up(event.x, event.y),
                    None => false,
                },
                None => false,
            };
            if clicked && released == Some(BTN_TOGGLE) {
                self.toggle_on = !self.toggle_on;
                self.buttons[BTN_TOGGLE].toggled = self.toggle_on;
            }
            // Emulated hover: the last touch position keeps the state layer.
            for button in &mut self.buttons {
                button.set_hover(event.x, event.y);
            }
        }
        self.draw();
    }

    fn on_tick(&mut self, now_ms: u64, _dt_ms: u32) -> i32 {
        self.advance_to(now_ms);
        self.draw();
        0
    }
}

qeapp_sdk::qeapp_app!(EffectsApp);
