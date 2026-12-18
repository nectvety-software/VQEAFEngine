// Rust probe for the Google Fonts library (fonts.rs).
//
// Same scenario and trace as fonts_probe/probe.c. The test copies fonts.rs
// next to this file as `fonts.rs` and compiles with rustc -O -D warnings.
#![allow(static_mut_refs)]

mod qeapp_sdk {
    pub mod api {
        pub type BlitFn = Option<
            unsafe extern "C" fn(i32, i32, i32, i32, i32, *const u16) -> i32,
        >;
        #[repr(C)]
        pub struct Raw {
            pub blit: BlitFn,
        }
        #[derive(Clone, Copy)]
        pub struct ApiV6 {
            pub raw: *const Raw,
        }
        impl ApiV6 {
            pub unsafe fn blit_pixels(
                &self,
                x: i32,
                y: i32,
                w: i32,
                h: i32,
                stride: i32,
                pixels: &[u16],
            ) -> Result<(), i32> {
                let f = unsafe { (*self.raw).blit }.ok_or(-1)?;
                let status = f(x, y, w, h, stride, pixels.as_ptr());
                if status == 0 {
                    Ok(())
                } else {
                    Err(status)
                }
            }
        }
    }
}

#[path = "fonts.rs"]
mod fonts;

static mut BLITS: i32 = 0;
static mut NONZERO: i32 = 0;
static mut CANVAS: [u16; 720 * 1560] = [0; 720 * 1560];
static mut MINX: i32 = 0;
static mut MINY: i32 = 0;
static mut MAXX: i32 = 0;
static mut MAXY: i32 = 0;

unsafe extern "C" fn cap_blit(
    x: i32,
    y: i32,
    w: i32,
    h: i32,
    stride: i32,
    px: *const u16,
) -> i32 {
    unsafe {
        BLITS += 1;
        for r in 0..h {
            for c in 0..w {
                let dx = x + c;
                let dy = y + r;
                let v = *px.add((r * stride + c) as usize);
                let inside = dx >= 0 && dx < 720 && dy >= 0 && dy < 1560;
                if inside {
                    *CANVAS.get_unchecked_mut((dy * 720 + dx) as usize) = v;
                }
                if inside && v != 0 {
                    NONZERO += 1;
                    if dx < MINX {
                        MINX = dx;
                    }
                    if dy < MINY {
                        MINY = dy;
                    }
                    if dx > MAXX {
                        MAXX = dx;
                    }
                    if dy > MAXY {
                        MAXY = dy;
                    }
                }
            }
        }
    }
    0
}

fn reset_stats() {
    unsafe {
        BLITS = 0;
        NONZERO = 0;
        MINX = 99999;
        MINY = 99999;
        MAXX = -1;
        MAXY = -1;
        CANVAS = [0; 720 * 1560];
    }
}

fn fnv1a_canvas() -> u64 {
    unsafe {
        let mut h: u64 = 1469598103934665603;
        let mut i = 0;
        while i < 720 * 1560 {
            h ^= *CANVAS.get_unchecked(i) as u64;
            h = h.wrapping_mul(1099511628211);
            i += 1;
        }
        h
    }
}

fn main() {
    let raw = qeapp_sdk::api::Raw {
        blit: Some(cap_blit),
    };
    let api = qeapp_sdk::api::ApiV6 { raw: &raw };
    println!(
        "api count={}/{} default={} line24={} base24={} cap24={}",
        fonts::family_count(),
        fonts::weight_count(),
        fonts::default_family(),
        fonts::line_height(24),
        fonts::baseline(24),
        fonts::cap_height(24)
    );
    println!(
        "api find={}/{}/{} label={}/{} scaled={}/{}",
        fonts::find_family("roboto"),
        fonts::find_family("bitcount-single"),
        fonts::find_family("nope"),
        fonts::family_label(0).unwrap_or("?"),
        fonts::family_label(5).unwrap_or("?"),
        fonts::scaled_size(24, 100),
        fonts::scaled_size(24, 150)
    );
    let sample = "Xin ch\u{00e0}o, QEAF! Ti\u{1ebf}ng Vi\u{1ec7}t \u{0110}\u{1eb7}ng \u{01af}\u{01a1} \u{20ab} \u{2014} 0123";
    for fam in 0..fonts::FAMILY_COUNT {
        for w in 0..3 {
            for si in 0..2 {
                let size = if si == 0 { 24 } else { 48 };
                let st = fonts::Style::new(fam, w, size, 0xFFFF, 0x0000);
                reset_stats();
                let m = fonts::measure(&st, sample);
                let d = fonts::draw_text(&api, 16, 20, &st, sample);
                let h = fnv1a_canvas();
                let (blits, nz, minx, miny, maxx, maxy) =
                    unsafe { (BLITS, NONZERO, MINX, MINY, MAXX, MAXY) };
                println!(
                    "draw fam={} w={} size={} measure={} ret={} blits={} nz={} box={},{}..{},{} canvas={:016x}",
                    fam, w, size, m, d, blits, nz, minx, miny, maxx, maxy, h
                );
            }
        }
    }

    reset_stats();
    let cun = fonts::Style::new(
        fonts::FAMILY_NOTO_SANS_CUNEIFORM,
        fonts::REGULAR,
        32,
        0xFFFF,
        0x0000,
    );
    let cuneiform = "\u{12000}\u{12031}\u{12400}";
    let cm = fonts::measure(&cun, cuneiform);
    let cd = fonts::draw_text(&api, 20, 200, &cun, cuneiform);
    let ch = fnv1a_canvas();
    let (blits, nz, minx, miny, maxx, maxy) = unsafe { (BLITS, NONZERO, MINX, MINY, MAXX, MAXY) };
    println!(
        "cuneiform measure={} ret={} blits={} nz={} box={},{}..{},{} canvas={:016x}",
        cm, cd, blits, nz, minx, miny, maxx, maxy, ch
    );

    reset_stats();
    let mut st = fonts::Style::new(fonts::FAMILY_UBUNTU, fonts::BOLD, 32, 0xFFFF, 0x0000);
    st.fallback = -1;
    let m1 = fonts::measure(&st, "\u{0102}\u{1ec6}\u{1ef8}");
    st.fallback = fonts::FAMILY_ROBOTO;
    reset_stats();
    let m2 = fonts::measure(&st, "\u{0102}\u{1ec6}\u{1ef8}");
    let d2 = fonts::draw_text(&api, 10, 10, &st, "\u{0102}\u{1ec6}\u{1ef8}");
    println!(
        "fallback none={} roboto={} draw={} nz={}",
        m1,
        m2,
        d2,
        unsafe { NONZERO }
    );
    println!(
        "supports ubuntu A={} bitcount A={} bitcount viet={}",
        fonts::supports(2, 0, 'A' as u32) as i32,
        fonts::supports(5, 0, 'A' as u32) as i32,
        fonts::supports(5, 0, 0x1EC7) as i32
    );
    println!(
        "supports cuneiform noto={} ubuntu={} noto_latin={} viet_ubuntu={} be_vietnam={}",
        fonts::supports(fonts::FAMILY_NOTO_SANS_CUNEIFORM, 0, 0x12000) as i32,
        fonts::supports(fonts::FAMILY_UBUNTU, 0, 0x12000) as i32,
        fonts::supports(fonts::FAMILY_NOTO_SANS_CUNEIFORM, 0, 'A' as u32) as i32,
        fonts::supports(fonts::FAMILY_UBUNTU, 0, 0x1EC7) as i32,
        fonts::supports(fonts::FAMILY_BE_VIETNAM_PRO, 0, 0x1EC7) as i32
    );

    reset_stats();
    st = fonts::Style::new(fonts::FAMILY_KANIT, fonts::REGULAR, 1, 0xFFFF, 0x0000);
    let tiny = fonts::draw_text(&api, 0, 0, &st, "Ag");
    st = fonts::Style::new(fonts::FAMILY_KANIT, fonts::REGULAR, 300, 0xFFFF, 0x0000);
    let big = fonts::measure(&st, "Ag");
    println!("clamp tiny={} big={}", tiny, big);

    reset_stats();
    st = fonts::Style::new(1, 0, 32, 0xFFFF, 0x0000);
    let clip = fonts::draw_text(&api, -20, -10, &st, "Clip");
    println!(
        "clip ret={} nz={} blits={}",
        clip,
        unsafe { NONZERO },
        unsafe { BLITS }
    );

    let mc = fonts::missing_count(5, 0, "A\u{1ebc}\u{1ec1}\u{1ef5}");
    let mc2 = fonts::glyph_advance(1, 0, 24, 'A' as u32);
    println!("extra missing={} advA={}", mc, mc2);
}
