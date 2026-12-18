// Rust harness for permissions.rs: prints the same trace as probe.c so the
// two implementations are compared line by line.
mod permissions;

use permissions::*;

fn main() {
    println!("catalog n={}", CATALOG.len());
    for entry in CATALOG {
        println!(
            "perm {} bit={} group={} class={} one={} ind={}",
            entry.name,
            entry.bit,
            entry.group,
            class_name(entry.class),
            entry.one_time as u8,
            entry.indicator as u8
        );
    }

    let abi = [
        "ui.display",
        "input.receive",
        "storage.read",
        "storage.write.app",
        "media.read",
        "net.internet",
    ];
    println!(
        "mask abi={} net={} unknown={}",
        mask(&abi),
        mask(&["net.internet"]),
        mask(&["nope"])
    );

    println!(
        "granted ui={} storage={}",
        granted(UI_DISPLAY, "ui.display") as u8,
        granted(UI_DISPLAY, "storage.read") as u8
    );
    println!(
        "available camera={} net={}",
        available("camera") as u8,
        available("net.internet") as u8
    );
    println!(
        "class camera={} special={}",
        class_name(info("camera").map_or(255, |p| p.class)),
        class_name(info("settings.accessibility").map_or(255, |p| p.class))
    );
    println!(
        "dialog storage={} camera={}",
        needs_dialog("storage.read") as u8,
        needs_dialog("camera") as u8
    );
    println!(
        "settings background.location={} accessibility={}",
        needs_settings("background.location") as u8,
        needs_settings("settings.accessibility") as u8
    );
    println!(
        "one_time camera={} storage={}",
        is_one_time("camera") as u8,
        is_one_time("storage.read") as u8
    );
    println!(
        "indicator record_audio={} storage={}",
        shows_indicator("record_audio") as u8,
        shows_indicator("storage.read") as u8
    );
    println!(
        "auto_reset 89={} 90={}",
        should_auto_reset(89) as u8,
        should_auto_reset(90) as u8
    );
    println!("ALL PASS");
}
