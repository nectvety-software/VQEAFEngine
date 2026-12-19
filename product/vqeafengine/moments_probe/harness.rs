// Rust harness for moments.rs: prints the same trace as probe.c.
mod moments;

use moments::*;

fn main() {
    for easing in 0..8u8 {
        print!("easing {} {}", easing, easing_name(easing));
        let mut t = 0;
        while t <= 256 {
            print!(" {}={}", t, ease(easing, t));
            t += 64;
        }
        println!();
    }

    let mut spring = Spring::new(0, 120, 20);
    spring.set_target(256);
    print!("spring");
    for i in 0..8 {
        print!(" {}={}", i, spring.step(16));
    }
    println!();

    let mut tween = Tween::new(400, 100, EASE_OUT_CUBIC, false, false);
    print!("tween");
    for i in 0..6 {
        let value = tween.step(100);
        let phase = tween.phase();
        print!(" {}={}/{}", i, value, phase);
    }
    println!(" done={}", tween.done as u8);

    for (i, p) in PRESETS.iter().enumerate() {
        println!(
            "preset {} {} {} {} {} {} {}",
            i,
            p.name,
            p.duration_ms,
            p.looped as u8,
            p.ping_pong as u8,
            kind_name(p.kind),
            easing_name(p.easing)
        );
    }

    for index in [0u8, 1, 13, 29] {
        print!("phase {}", index);
        for t in [0u32, 500, 1000, 2000, 3000] {
            print!(" {}={}", t, phase(index, t));
        }
        println!();
    }

    println!(
        "misc one={} stagger={} phase_value={}",
        ONE,
        stagger(3, 40),
        phase_value(0, 500)
    );

    println!("ALL PASS");
}
