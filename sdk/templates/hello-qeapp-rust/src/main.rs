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

struct HelloApp {
    api: ApiV6,
    started: bool,
}

impl QeappApp for HelloApp {
    // The device advertises exactly one table version (VQEAF_APP_API_V6_VERSION
    // == 6u), and `ApiTable::from_raw` rejects anything whose header does not
    // match `Self::VERSION` exactly. Declaring ApiV5 here therefore made
    // `create()` return NULL on every real device -- create() is the version
    // check, so a mismatch looks like a null handle rather than an error.
    type Api = ApiV6;

    fn new(api: &ApiV6) -> Self {
        Self {
            api: *api,
            started: false,
        }
    }

    fn start(&mut self) -> i32 {
        if self.started {
            return 0;
        }
        self.started = true;
        if unsafe { self.api.log("Hello Rust QEAPP: start") }.is_err() {
            return -1;
        }
        // v6 typography: whole 8px cells, explicit palette, measured layout.
        // 0xFF/0x00 are RGB565 white/black; the surface behind the text is the
        // screen, which the runtime paints before start() is called.
        const WHITE: u16 = 0xFFFF;
        const BLACK: u16 = 0x0000;
        let drawn = unsafe {
            self.api.fill_rounded_rect(24, 88, 672, 180, 24, 0xFFFF)
                .and_then(|()| self.api.draw_text_ex(
                    48, 120, "Hello from Rust QEAPP v6", 48, TEXT_WEIGHT_BOLD, BLACK, WHITE))
                .and_then(|()| self.api.draw_text_ex(
                    48, 184, "QEAF ABI v6 typography", 24, TEXT_WEIGHT_REGULAR, BLACK, WHITE))
        };
        if drawn.is_ok() {
            0
        } else {
            -1
        }
    }

    fn stop(&mut self) -> i32 {
        self.started = false;
        if unsafe { self.api.log("Hello Rust QEAPP: stop") }.is_ok() {
            0
        } else {
            -1
        }
    }
}

qeapp_sdk::qeapp_app!(HelloApp);
