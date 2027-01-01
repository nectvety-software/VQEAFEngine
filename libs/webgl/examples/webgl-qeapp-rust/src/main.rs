//! Rotating cube: 240x240 render, shown 3x with blit_pixels.
#![cfg_attr(not(qeapp_combined_crate), no_std)]
#[cfg(qeapp_combined_crate)]
use crate::qeapp as qeapp_sdk;
#[cfg(not(qeapp_combined_crate))]
extern crate qeapp_sdk;
use qeapp_sdk::prelude::*;
#[cfg(not(qeapp_combined_crate))]
#[panic_handler]
fn panic(_: &core::panic::PanicInfo<'_>) -> ! { loop {} }

mod webgl;
use webgl::*;

const N: usize = 240;
static mut COLOR: [u16; N * N] = [0; N * N];
static mut DEPTH: [i32; N * N] = [0; N * N];

struct App { api: ApiV7, angle: i32 }

impl QeappApp for App {
    type Api = ApiV7;
    fn new(api: &ApiV7) -> Self { App { api: *api, angle: 30 } }
    fn start(&mut self) -> i32 { self.draw(); 0 }
    fn stop(&mut self) -> i32 { 0 }
    fn on_tick(&mut self, _now: u64, dt_ms: u32) -> i32 {
        self.angle = (self.angle + dt_ms.min(100) as i32 / 16) % 360;
        self.draw();
        0
    }
}

impl App {
    fn draw(&self) {
        // Single-threaded app: these are the only references.
        let (c, d) = unsafe { (&mut *core::ptr::addr_of_mut!(COLOR), &mut *core::ptr::addr_of_mut!(DEPTH)) };
        let Some(mut gl) = Context::new(c, d, N, N) else { return };
        gl.clear(0x0A28);
        let model = mat_mul(&translate(0, 0, fx(-5)), &mat_mul(&rotate_x(25), &rotate_y(self.angle)));
        let mvp = mat_mul(&perspective(ONE * 2, N, N), &model);
        gl.draw_elements(&mvp, &CUBE, &CUBE_INDICES, 0xFD00, [0, 0, ONE]);
        let mut line = [0u16; 720];
        for (y, row) in gl.pixels().chunks_exact(N).enumerate() {
            for (out, p) in line.chunks_exact_mut(3).zip(row) {
                for o in out { *o = *p; }
            }
            for r in 0..3 {
                let _ = unsafe { self.api.blit_pixels(0, 300 + y as i32 * 3 + r, 720, 1, 720, &line) };
            }
        }
    }
}

qeapp_sdk::qeapp_app!(App);
