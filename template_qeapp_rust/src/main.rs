//! Rust native QEAPP entry point (ABI v6).
//!
//! The C template draws `design/ui.json`; this one is hand-written on purpose,
//! because the whole point of the Rust scaffold is to show how the ABI v6
//! table is driven from Rust. Both compile to the same `.qen` module and run on
//! the same runtime, so the choice is a language preference, not a capability
//! difference.
//!
//! Freestanding: `#![no_std]`, no allocator, no libc, `panic = "abort"`. Every
//! OS call goes through the `ApiV6` table handed to `create()`.

#![cfg_attr(not(qeapp_combined_crate), no_std)]

#[cfg(qeapp_combined_crate)]
use crate::qeapp as qeapp_sdk;

#[cfg(not(qeapp_combined_crate))]
extern crate qeapp_sdk;

use qeapp_sdk::prelude::*;

#[cfg(not(qeapp_combined_crate))]
#[panic_handler]
fn panic(_info: &core::panic::PanicInfo<'_>) -> ! {
    loop {}
}

// RGB565. The surface behind the text is painted by the runtime before start()
// is called, so the panel colour here has to be drawn by the app itself.
const WHITE: u16 = 0xFFFF;
const INK: u16 = 0x0000;
const CARD: u16 = 0x2945; // a dim blue-grey, so the white card reads as raised
const ACCENT: u16 = 0x0660;

struct RustApp {
    api: ApiV6,
    taps: u32,
    started: bool,
}

impl QeappApp for RustApp {
    // The device advertises exactly one table version (`VQEAF_APP_API_V6_VERSION`
    // == 6), and `ApiTable::from_raw` rejects a header that does not match
    // `Self::VERSION` exactly. Declaring `ApiV5` here makes `create()` return
    // null on every real device, which looks like a broken handle rather than a
    // version mismatch.
    type Api = ApiV6;

    fn new(api: &ApiV6) -> Self {
        Self {
            api: *api,
            taps: 0,
            started: false,
        }
    }

    fn start(&mut self) -> i32 {
        if self.started {
            return 0;
        }
        self.started = true;
        if unsafe { self.api.log("Rust QEAPP v6: start") }.is_err() {
            return -1;
        }
        self.draw(0);
        0
    }

    fn stop(&mut self) -> i32 {
        self.started = false;
        if unsafe { self.api.log("Rust QEAPP v6: stop") }.is_ok() {
            0
        } else {
            -1
        }
    }

    fn on_input(&mut self, event: &InputEvent) {
        // Only react to presses: a release would double-count every tap.
        if event.kind != INPUT_TOUCH || event.pressed == 0 {
            return;
        }
        self.taps = self.taps.wrapping_add(1);
        self.draw(self.taps);
    }
}

impl RustApp {
    /// Repaints the whole canvas. The framebuffer has no persistence between
    /// frames, so every draw call has to repaint what it covers.
    fn draw(&self, taps: u32) {
        // A cheap three-digit counter, because `format!` needs an allocator and
        // this crate is `no_std`. Clamped at 999 rather than wrapping, so the
        // label never shows a number that is not the real tap count.
        let count = if taps > 999 { 999 } else { taps };
        let mut digits = [b'0'; 3];
        digits[0] += (count / 100 % 10) as u8;
        digits[1] += (count / 10 % 10) as u8;
        digits[2] += (count % 10) as u8;
        // Only ASCII digits were written above, so the bytes are valid UTF-8 by
        // construction. `from_utf8` is not usable here: it pulls in the
        // fallible-validation symbol, and a native module has no libc to
        // resolve it against. The unchecked form is a pure function of the
        // input and adds no linkage.
        let taps_text: &str = unsafe { core::str::from_utf8_unchecked(&digits) };

        let api = &self.api;
        unsafe {
            // Backdrop, then a raised card, then the type on top of it.
            let _ = api.fill_rounded_rect(0, 0, 720, 1560, 0, CARD);
            let _ = api.draw_elevation(48, 120, 624, 360, 28, 2);
            let _ = api.fill_rounded_rect(48, 120, 624, 360, 28, WHITE);
            let _ = api.draw_text_ex(
                80,
                168,
                "Hello from Rust",
                56,
                TEXT_WEIGHT_BOLD,
                INK,
                WHITE,
            );
            let _ = api.draw_text_ex(
                80,
                248,
                "QEAF ABI v6 typography",
                24,
                TEXT_WEIGHT_REGULAR,
                INK,
                WHITE,
            );
            let _ = api.draw_text_ex(80, 320, "taps:", 24, TEXT_WEIGHT_REGULAR, INK, WHITE);
            let _ = api.draw_text_ex(176, 320, taps_text, 32, TEXT_WEIGHT_BOLD, INK, WHITE);
            // A filled pill, so the accent colour and the corner maths are
            // visible in the first frame instead of only after a tap.
            let _ = api.fill_rounded_rect(80, 384, 200, 56, 28, ACCENT);
        }
    }
}

qeapp_sdk::qeapp_app!(RustApp);
