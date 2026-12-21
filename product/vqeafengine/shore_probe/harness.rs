// Rust harness for shore_ui.rs: prints the same trace as probe.c.
mod shore_ui;

use shore_ui::*;

fn main() {
    println!(
        "sin 0={} 256={} 512={} 768={}",
        sin(0),
        sin(256),
        sin(512),
        sin(768)
    );

    for bay in 0..BAYS as i32 {
        print!("tide {}", bay);
        for minute in [0, 180, 360, 540, 720, 1080, 1439] {
            print!(" {}:{}", minute, tide_level(bay, minute));
        }
        println!();
    }
    let t = tide(1, 400);
    println!(
        "next level={} high={} minute={}",
        t.level, t.next_high, t.next_minute
    );

    let samples: [u16; 7] = [170, 320, 810, 630, 430, 860, 550];
    let mut timeline = Timeline::new();
    let rc = timeline.init(&samples);
    println!(
        "timeline count={} min={} max={}",
        timeline.count, timeline.raw_min, timeline.raw_max
    );
    let _ = rc;
    for position in [0, 250, 500, 750, 1000] {
        let index = timeline.seek(position);
        println!("seek {}={}/{}", position, index, timeline.value());
    }

    let mut feed = Feed::new();
    let seqs = [1u32, 2, 4, 4, 3, 6];
    let values = [410, 415, 430, 430, 420, 445];
    for i in 0..6 {
        println!("feed {}={}", seqs[i], feed.push(seqs[i], values[i], true));
    }
    println!(
        "feed count={} last={} missing={} duplicates={} order={},{},{}",
        feed.count,
        feed.last_seq,
        feed.missing,
        feed.duplicates,
        feed.samples[0].seq,
        feed.samples[1].seq,
        feed.samples[2].seq
    );

    let mut light = Light::new();
    light.set_brightness(80);
    light.set_temperature(30);
    println!(
        "light warm={} cool={} on={}",
        light.warm(),
        light.cool(),
        light.on as u8
    );

    let mut keypad = Keypad::new(-2000, 0, 5, 2, -1230);
    println!(
        "keypad init={} value={} valid={}",
        keypad.as_str(),
        keypad.value(),
        keypad.valid() as u8
    );
    let _ = keypad.backspace();
    let _ = keypad.backspace();
    let _ = keypad.digit(5);
    let _ = keypad.digit(0);
    let _ = keypad.digit(0);
    let committed = keypad.commit().unwrap_or(0);
    println!(
        "keypad edit={} value={} valid={} commit={} out={}",
        keypad.as_str(),
        keypad.value(),
        keypad.valid() as u8,
        if keypad.commit().is_some() { 1 } else { -1 },
        committed
    );

    let l = layout(480, 320, SHAPE_RECT);
    println!(
        "layout 480x320 columns={} pad={} target={} flags={}",
        l.columns, l.pad, l.touch_target, l.flags
    );
    let wide = layout(480, 240, SHAPE_RECT);
    println!("layout 480x240 columns={} flags={}", wide.columns, wide.flags);
    let round = layout(160, 160, SHAPE_ROUND);
    println!(
        "layout 160 round columns={} pad={} target={} flags={}",
        round.columns, round.pad, round.touch_target, round.flags
    );

    let sand = theme(0);
    let deep = theme(1);
    println!(
        "theme sand={:04X}/{:04X} deep={:04X} textluma={} contrast={}",
        sand.bg,
        sand.accent,
        deep.bg,
        luma(sand.text),
        contrast(sand.text, sand.bg)
    );

    println!("ALL PASS");
}
