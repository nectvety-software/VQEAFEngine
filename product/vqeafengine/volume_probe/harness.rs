// Shared behavioral probe for volume.rs (Rust).
// Compiled as main.rs next to a copy of volume.rs; runs the same scenario as
// volume_probe/probe.c and must print the same trace line for line.
#![allow(unused_assignments)]
mod volume;
use volume::*;

use core::ffi::c_void;

static mut FAIL_COUNT: i32 = 0;

fn check(name: &str, cond: bool) {
    if cond {
        println!("check {} ok", name);
    } else {
        println!("check {} FAIL", name);
        unsafe {
            FAIL_COUNT += 1;
        }
    }
}

struct FakeHost {
    state: [i32; STATE_COUNT],
    apply_stream: [i32; 64],
    apply_level: [i32; 64],
    apply_count: i32,
    call_active: i32,
    now: u32,
    writes: i32,
}

impl FakeHost {
    fn reset(now: u32) -> Self {
        Self {
            state: [-1; STATE_COUNT],
            apply_stream: [0; 64],
            apply_level: [0; 64],
            apply_count: 0,
            call_active: 0,
            now,
            writes: 0,
        }
    }
}

unsafe fn fake_read(user: *mut c_void, key: i32, fallback: i32) -> i32 {
    unsafe {
        let h = &*(user as *const FakeHost);
        if key < 0 || key as usize >= STATE_COUNT {
            return fallback;
        }
        let value = *h.state.get_unchecked(key as usize);
        if value >= 0 {
            value
        } else {
            fallback
        }
    }
}

unsafe fn fake_write(user: *mut c_void, key: i32, value: i32) {
    unsafe {
        let h = &mut *(user as *mut FakeHost);
        if key < 0 || key as usize >= STATE_COUNT {
            return;
        }
        *h.state.get_unchecked_mut(key as usize) = value;
        h.writes += 1;
    }
}

unsafe fn fake_apply(user: *mut c_void, stream: i32, level: i32) {
    unsafe {
        let h = &mut *(user as *mut FakeHost);
        if h.apply_count < 64 {
            let i = h.apply_count as usize;
            *h.apply_stream.get_unchecked_mut(i) = stream;
            *h.apply_level.get_unchecked_mut(i) = level;
            h.apply_count += 1;
        }
    }
}

unsafe fn fake_call_active(user: *mut c_void) -> i32 {
    unsafe { (*(user as *const FakeHost)).call_active }
}

unsafe fn fake_now(user: *mut c_void) -> u32 {
    unsafe { (*(user as *const FakeHost)).now }
}

fn fake_host(h: &mut FakeHost) -> Host {
    Host {
        ctx: h as *mut FakeHost as *mut c_void,
        read_state: Some(fake_read),
        write_state: Some(fake_write),
        apply: Some(fake_apply),
        call_active: Some(fake_call_active),
        now_ms: Some(fake_now),
    }
}

fn print_applies(label: &str, h: &FakeHost) {
    println!("applies {} n={}", label, h.apply_count);
    for i in 0..h.apply_count {
        let idx = i as usize;
        println!(
            "apply {} stream={} level={}",
            i,
            h.apply_stream[idx], h.apply_level[idx]
        );
    }
}

struct Recorder {
    rects: i32,
    texts: i32,
    hash: u64,
}

impl Recorder {
    fn new() -> Self {
        Self {
            rects: 0,
            texts: 0,
            hash: 1469598103934665603,
        }
    }

    fn reset(&mut self) {
        self.rects = 0;
        self.texts = 0;
        self.hash = 1469598103934665603;
    }

    fn mix(&mut self, v: u32) {
        self.hash ^= v as u64;
        self.hash = self.hash.wrapping_mul(1099511628211);
    }
}

impl Renderer for Recorder {
    fn rect(&mut self, x: i32, y: i32, w: i32, h: i32, radius: i32, colour: u16) {
        self.rects += 1;
        self.mix(x as u32);
        self.mix(y as u32);
        self.mix(w as u32);
        self.mix(h as u32);
        self.mix(radius as u32);
        self.mix(colour as u32);
    }

    fn text(&mut self, x: i32, y: i32, s: &str, size: u32, colour: u16) {
        self.texts += 1;
        self.mix(x as u32);
        self.mix(y as u32);
        self.mix(size);
        self.mix(colour as u32);
        for b in s.bytes() {
            self.mix(b as u32);
        }
    }

    fn text_width(&mut self, s: &str, size: u32) -> i32 {
        (s.len() as i32) * ((size / 4) as i32)
    }
}

fn print_draw(label: &str, rec: &Recorder) {
    println!(
        "draw {} rects={} texts={} hash={:016x}",
        label, rec.rects, rec.texts, rec.hash
    );
}

fn main() {
    /* constants and names */
    check(
        "const_streams",
        STREAM_MEDIA == 0 && STREAM_CALL == 1 && STREAM_ALARM == 2 && STREAM_COUNT == 3,
    );
    check(
        "const_limits",
        LEVEL_MIN == 0 && LEVEL_MAX == 100 && DEFAULT_LEVEL == 50 && KEY_STEP == 10,
    );
    check(
        "const_timers",
        HOLD_DELAY_MS == 400
            && HOLD_REPEAT_MS == 80
            && HIDE_MS == 1600
            && HIDE_EXPANDED_MS == 4000,
    );
    check(
        "const_keys",
        KEY_VOLUME_DOWN == 114 && KEY_VOLUME_UP == 115,
    );
    check(
        "const_state_keys",
        STATE_VOLUME == 0
            && STATE_VOLUME_CALL == 1
            && STATE_VOLUME_ALARM == 2
            && STATE_MUTED == 3
            && STATE_DND == 4
            && STATE_PREV_MEDIA == 5
            && STATE_PREV_CALL == 6
            && STATE_COUNT == 7,
    );
    check(
        "state_names",
        state_name(STATE_VOLUME) == "volume"
            && state_name(STATE_VOLUME_CALL) == "volume_call"
            && state_name(STATE_VOLUME_ALARM) == "volume_alarm"
            && state_name(STATE_MUTED) == "volume_muted"
            && state_name(STATE_DND) == "dnd"
            && state_name(STATE_PREV_MEDIA) == "volume_prev"
            && state_name(STATE_PREV_CALL) == "volume_call_prev"
            && state_name(99) == "",
    );
    check(
        "stream_names",
        stream_name(STREAM_MEDIA) == "media"
            && stream_name(STREAM_CALL) == "call"
            && stream_name(STREAM_ALARM) == "alarm",
    );
    check(
        "stream_keys",
        stream_key(STREAM_MEDIA) == STATE_VOLUME
            && stream_key(STREAM_CALL) == STATE_VOLUME_CALL
            && stream_key(STREAM_ALARM) == STATE_VOLUME_ALARM,
    );
    check("palette_panel", palette::PANEL == rgb(23, 28, 34));
    check("palette_panel2", palette::PANEL2 == rgb(32, 38, 46));
    check("palette_accent", palette::ACCENT == rgb(43, 176, 149));

    /* geometry */
    check("unit_720", unit(720, 1560) == 2);
    check("unit_360", unit(360, 640) == 1);
    check("unit_small", unit(100, 100) == 1);
    check("unit_1080", unit(1080, 2340) == 3);
    let (pill, mute) = pill_rect(720, 1560);
    check(
        "pill_720",
        pill.x == 584 && pill.y == 506 && pill.w == 112 && pill.h == 424,
    );
    check(
        "mute_720",
        mute.x == 592 && mute.y == 958 && mute.w == 96 && mute.h == 96,
    );
    let (pill, mute) = pill_rect(360, 640);
    check(
        "pill_360",
        pill.x == 292 && pill.y == 183 && pill.w == 56 && pill.h == 212,
    );
    check(
        "mute_360",
        mute.x == 296 && mute.y == 409 && mute.w == 48 && mute.h == 48,
    );
    let (card, bars, btns) = panel_rect(720, 1560);
    check(
        "card_720",
        card.x == 96 && card.y == 484 && card.w == 600 && card.h == 464,
    );
    check(
        "bar0_720",
        bars[0].x == 176 && bars[0].y == 528 && bars[0].w == 60 && bars[0].h == 312,
    );
    check(
        "bar1_720",
        bars[1].x == 365 && bars[1].y == 528 && bars[1].w == 60 && bars[1].h == 312,
    );
    check(
        "bar2_720",
        bars[2].x == 554 && bars[2].y == 528 && bars[2].w == 60 && bars[2].h == 312,
    );
    check(
        "btns_720",
        btns.x == 96 && btns.y == 972 && btns.w == 600 && btns.h == 104,
    );
    check("level_at_top", level_at(&bars[0], 528) == 100);
    check("level_at_mid", level_at(&bars[0], 684) == 50);
    check("level_at_bottom", level_at(&bars[0], 840) == 0);
    check("level_at_clamp_hi", level_at(&bars[0], 10) == 100);
    check("level_at_clamp_lo", level_at(&bars[0], 2000) == 0);
    check("hit_stream_0", hit_stream(720, 1560, 206, 600) == 0);
    check("hit_stream_1", hit_stream(720, 1560, 395, 600) == 1);
    check("hit_stream_2", hit_stream(720, 1560, 584, 600) == 2);
    check("hit_stream_pad", hit_stream(720, 1560, 165, 600) == 0);
    check("hit_stream_none", hit_stream(720, 1560, 95, 600) == -1);

    /* default in-memory model */
    let mut v = Volume::new();
    check("default_media", v.level() == 50);
    check("default_call", v.call_level() == 50);
    check("default_alarm", v.alarm_level() == 50);
    check(
        "default_flags",
        !v.muted()
            && !v.dnd()
            && !v.active()
            && !v.holding()
            && !v.expanded()
            && v.focus() == 0
            && !v.dragging(),
    );

    /* step, clamp and hidden timeout */
    v.set_clock(1000);
    check("step_up_15", v.step(15) == 65);
    check("step_level", v.level() == 65);
    check("active_after_step", v.active());
    v.set_clock(2600);
    check("active_deadline", v.active());
    v.set_clock(2601);
    check("inactive_after_deadline", !v.active());
    check("step_clamp_hi", v.step(1000) == 100);
    check("step_clamp_lo", v.step(-1000) == 0);
    check("alarm_untouched", v.alarm_level() == 50);
    check("call_follows_media", v.call_level() == 0);

    /* host keys: press, hold repeats, release */
    let mut fh = FakeHost::reset(1000);
    let host = fake_host(&mut fh);
    let mut hv = Volume::with_host(host);
    check("host_default_media", hv.level() == 50);
    hv.key(115, true);
    check("key_up_60", hv.level() == 60);
    check("key_holding", hv.holding());
    check(
        "key_apply_press",
        fh.apply_count == 1 && fh.apply_stream[0] == STREAM_MEDIA && fh.apply_level[0] == 60,
    );
    check("tick_dirty_press", hv.tick());
    check("tick_idle_before_repeat", !hv.tick());
    fh.now = 1399;
    check("tick_1399", !hv.tick() && hv.level() == 60);
    fh.now = 1400;
    check("repeat_1400", hv.tick() && hv.level() == 70);
    check("repeat_no_apply", fh.apply_count == 1);
    fh.now = 1479;
    check("tick_dirty_after_repeat", hv.tick());
    check("tick_idle_1479", !hv.tick());
    fh.now = 1480;
    check("repeat_1480", hv.tick() && hv.level() == 80);
    fh.now = 1560;
    check("repeat_1560", hv.tick() && hv.level() == 90);
    fh.now = 1640;
    check("repeat_1640", hv.tick() && hv.level() == 100);
    fh.now = 1720;
    check("repeat_clamped", hv.tick() && hv.level() == 100);
    check("repeats_never_apply", fh.apply_count == 1);
    fh.now = 1750;
    hv.key(115, false);
    check("release_stops_hold", !hv.holding());
    check(
        "release_applies_once",
        fh.apply_count == 2 && fh.apply_stream[1] == STREAM_MEDIA && fh.apply_level[1] == 100,
    );

    fh.now = 2000;
    hv.key(114, true);
    check("key_down_90", hv.level() == 90);
    check(
        "key_down_apply",
        fh.apply_count == 3 && fh.apply_stream[2] == STREAM_MEDIA && fh.apply_level[2] == 90,
    );
    check("tick_clear_2000", hv.tick());
    fh.now = 2399;
    check("tick_2399", !hv.tick());
    fh.now = 2400;
    check("repeat_down_2400", hv.tick() && hv.level() == 80);
    fh.now = 2480;
    check("repeat_down_2480", hv.tick() && hv.level() == 70);
    fh.now = 2500;
    check("tick_dirty_2500", hv.tick());
    check("tick_idle_2500", !hv.tick());
    check("repeats_still_no_apply", fh.apply_count == 3);
    fh.now = 2510;
    hv.key(114, false);
    check(
        "release_down_70",
        fh.apply_count == 4 && fh.apply_stream[3] == STREAM_MEDIA && fh.apply_level[3] == 70,
    );
    fh.now = 2600;
    hv.key(30, true);
    check("key_other_ignored", hv.level() == 70 && !hv.holding());

    /* call_active routes keys to the call stream */
    fh.call_active = 1;
    fh.now = 3000;
    hv.key(115, true);
    check(
        "call_key_up_80",
        hv.call_level() == 80 && hv.level() == 70,
    );
    check(
        "call_key_apply",
        fh.apply_count == 5 && fh.apply_stream[4] == STREAM_CALL && fh.apply_level[4] == 80,
    );
    fh.now = 3010;
    hv.key(115, false);
    check(
        "call_release_apply",
        fh.apply_count == 6 && fh.apply_stream[5] == STREAM_CALL && fh.apply_level[5] == 80,
    );
    fh.call_active = 0;

    /* expanded panel: focus keys, tap/drag/drop, collapse, auto-hide */
    fh = FakeHost::reset(5000);
    fh.state[STATE_VOLUME as usize] = 40;
    fh.state[STATE_VOLUME_CALL as usize] = 60;
    fh.state[STATE_VOLUME_ALARM as usize] = 30;
    let host = fake_host(&mut fh);
    hv = Volume::with_host(host);
    check(
        "host_loaded_levels",
        hv.level() == 40 && hv.call_level() == 60 && hv.alarm_level() == 30,
    );
    hv.expand();
    check("expand_state", hv.expanded() && hv.focus() == 0);
    check("expand_dirty", hv.tick());
    check("expand_idle", !hv.tick());
    fh.now = 5100;
    hv.key(115, true);
    check(
        "focus_key_media",
        hv.level() == 50
            && fh.apply_count == 1
            && fh.apply_stream[0] == STREAM_MEDIA
            && fh.apply_level[0] == 50,
    );
    fh.now = 5110;
    hv.key(115, false);
    check(
        "focus_key_release",
        fh.apply_count == 2 && fh.apply_stream[1] == STREAM_MEDIA && fh.apply_level[1] == 50,
    );
    fh.now = 5150;
    check("tap_bar1", hv.tap(720, 1560, 395, 606));
    check(
        "tap_bar1_state",
        hv.call_level() == 75 && hv.focus() == 1 && hv.dragging() && hv.expanded(),
    );
    check(
        "tap_bar1_apply",
        fh.apply_count == 3 && fh.apply_stream[2] == STREAM_CALL && fh.apply_level[2] == 75,
    );
    fh.now = 5200;
    check("drag_bar1", hv.drag(720, 1560, 395, 684));
    check(
        "drag_bar1_state",
        hv.call_level() == 50 && hv.focus() == 1 && hv.dragging(),
    );
    check("drag_no_apply", fh.apply_count == 3);
    check("drag_return_dragging", hv.drag(720, 1560, 395, 400));
    check("drag_level_kept", hv.call_level() == 50);
    hv.drop_drag();
    check("drop_state", !hv.dragging() && hv.call_level() == 50);
    check(
        "drop_apply",
        fh.apply_count == 4 && fh.apply_stream[3] == STREAM_CALL && fh.apply_level[3] == 50,
    );
    fh.now = 6000;
    hv.key(115, true);
    check(
        "focus_key_call_60",
        hv.call_level() == 60
            && hv.level() == 50
            && fh.apply_count == 5
            && fh.apply_stream[4] == STREAM_CALL
            && fh.apply_level[4] == 60,
    );
    fh.now = 6010;
    hv.key(115, false);
    check(
        "focus_key_call_release",
        fh.apply_count == 6 && fh.apply_stream[5] == STREAM_CALL && fh.apply_level[5] == 60,
    );
    check("tap_outside", hv.tap(720, 1560, 10, 10));
    check(
        "tap_outside_state",
        !hv.expanded() && hv.call_level() == 60,
    );
    check("collapse_dirty", hv.tick());
    check("collapse_idle", !hv.tick());
    fh.now = 7000;
    hv.expand();
    check("expand_again_dirty", hv.tick());
    fh.now = 11000;
    check("auto_hide_exact", !hv.tick() && hv.expanded());
    fh.now = 11001;
    check("auto_hide_after", hv.tick() && !hv.expanded());
    check("auto_hide_next", !hv.tick());
    print_applies("focus", &fh);

    /* expanded buttons: mute, unmute, DND, DND off, card tap */
    fh = FakeHost::reset(2000);
    fh.state[STATE_VOLUME as usize] = 40;
    fh.state[STATE_VOLUME_CALL as usize] = 60;
    fh.state[STATE_VOLUME_ALARM as usize] = 30;
    let host = fake_host(&mut fh);
    hv = Volume::with_host(host);
    hv.expand();
    check("btn_expand_dirty", hv.tick());
    fh.now = 2100;
    check("tap_mute_half", hv.tap(720, 1560, 246, 1024));
    check(
        "mute_on_state",
        hv.muted()
            && hv.level() == 0
            && hv.call_level() == 0
            && hv.focus() == 1
            && fh.state[STATE_PREV_MEDIA as usize] == 40
            && fh.state[STATE_PREV_CALL as usize] == 60,
    );
    check(
        "mute_on_applies",
        fh.apply_count == 2
            && fh.apply_stream[0] == STREAM_MEDIA
            && fh.apply_level[0] == 0
            && fh.apply_stream[1] == STREAM_CALL
            && fh.apply_level[1] == 0,
    );
    fh.now = 2200;
    check("tap_mute_half_off", hv.tap(720, 1560, 246, 1024));
    check(
        "mute_off_state",
        !hv.muted() && hv.level() == 40 && hv.call_level() == 60 && hv.focus() == 1,
    );
    check(
        "mute_off_applies",
        fh.apply_count == 4
            && fh.apply_stream[2] == STREAM_MEDIA
            && fh.apply_level[2] == 40
            && fh.apply_stream[3] == STREAM_CALL
            && fh.apply_level[3] == 60,
    );
    fh.now = 2300;
    check("tap_dnd_half", hv.tap(720, 1560, 500, 1024));
    check(
        "dnd_on_state",
        hv.dnd()
            && hv.call_level() == 0
            && hv.level() == 40
            && fh.state[STATE_PREV_CALL as usize] == 60,
    );
    check(
        "dnd_on_apply",
        fh.apply_count == 5 && fh.apply_stream[4] == STREAM_CALL && fh.apply_level[4] == 0,
    );
    fh.now = 2400;
    check("tap_dnd_half_off", hv.tap(720, 1560, 500, 1024));
    check("dnd_off_state", !hv.dnd() && hv.call_level() == 60);
    check(
        "dnd_off_apply",
        fh.apply_count == 6 && fh.apply_stream[5] == STREAM_CALL && fh.apply_level[5] == 60,
    );
    fh.now = 2500;
    check("tap_card_inside", hv.tap(720, 1560, 120, 500));
    check("tap_card_state", hv.expanded() && hv.call_level() == 60);
    check("card_dirty", hv.tick());
    check("card_idle", !hv.tick());
    v.set_clock(2500);
    check("active_from_host", hv.active());
    fh.now = 6500;
    check("card_deadline", hv.active());
    fh.now = 6501;
    check("card_expired", !hv.active());
    check("card_collapsed", hv.tick() && !hv.expanded());
    check("card_collapsed_idle", !hv.tick());
    print_applies("buttons", &fh);

    /* collapsed mute button and pill */
    fh.now = 7000;
    hv.set_stream(STREAM_MEDIA, 40, false);
    check("show_dirty", hv.tick());
    check("show_idle", !hv.tick());
    check("tap_collapsed_mute", hv.tap(720, 1560, 640, 1006));
    check(
        "collapsed_muted",
        hv.muted() && hv.level() == 0 && hv.call_level() == 0,
    );
    fh.now = 7100;
    check("tap_collapsed_mute_off", hv.tap(720, 1560, 640, 1006));
    check(
        "collapsed_unmuted",
        !hv.muted() && hv.level() == 40 && hv.call_level() == 60,
    );
    fh.now = 7200;
    check("tap_pill", hv.tap(720, 1560, 640, 606));
    check("pill_expanded", hv.expanded());
    check("pill_dirty", hv.tick());
    fh.now = 7300;
    check("tap_pill_outside", hv.tap(720, 1560, 10, 10));
    check("pill_collapsed", !hv.expanded());
    check("pill_collapse_dirty", hv.tick());
    fh.now = 9000;
    check(
        "inactive_taps",
        !hv.tap(720, 1560, 640, 606)
            && !hv.tap(720, 1560, 640, 1006)
            && !hv.drag(720, 1560, 395, 600),
    );
    let mut rec = Recorder::new();
    hv.draw(720, 1560, &mut rec);
    print_draw("inactive", &rec);
    print_applies("collapsed", &fh);

    /* in-memory mute / dnd */
    let mut v = Volume::new();
    v.set_clock(500);
    check("inmem_step_60", v.step(10) == 60);
    v.toggle_mute();
    check(
        "inmem_mute_on",
        v.muted() && v.level() == 0 && v.call_level() == 0,
    );
    check("inmem_unmute_ready", v.tick());
    v.toggle_mute();
    check(
        "inmem_mute_off",
        !v.muted() && v.level() == 60 && v.call_level() == 60,
    );

    let mut v = Volume::new();
    v.set_clock(100);
    v.step(20);
    v.toggle_dnd();
    check(
        "inmem_dnd_on",
        v.dnd() && v.call_level() == 0 && v.level() == 70,
    );
    v.toggle_dnd();
    check("inmem_dnd_off", !v.dnd() && v.call_level() == 70);

    /* unmute with no saved levels: media 50, call follows media */
    fh = FakeHost::reset(300);
    fh.state[STATE_VOLUME as usize] = 0;
    fh.state[STATE_VOLUME_CALL as usize] = 0;
    fh.state[STATE_MUTED as usize] = 1;
    let host = fake_host(&mut fh);
    hv = Volume::with_host(host);
    hv.toggle_mute();
    check(
        "unmute_default_levels",
        !hv.muted() && hv.level() == 50 && hv.call_level() == 50,
    );
    print_applies("unmute_default", &fh);

    /* drawing traces */
    fh = FakeHost::reset(1000);
    fh.state[STATE_VOLUME as usize] = 65;
    fh.state[STATE_VOLUME_CALL as usize] = 40;
    fh.state[STATE_VOLUME_ALARM as usize] = 0;
    let host = fake_host(&mut fh);
    hv = Volume::with_host(host);
    hv.set_stream(STREAM_MEDIA, 65, false);
    rec.reset();
    hv.draw(720, 1560, &mut rec);
    print_draw("collapsed", &rec);

    fh.now = 1100;
    hv.toggle_mute();
    rec.reset();
    hv.draw(720, 1560, &mut rec);
    print_draw("collapsed_muted", &rec);

    fh.now = 1200;
    hv.toggle_mute();
    fh.now = 1250;
    hv.expand();
    hv.set_stream(STREAM_MEDIA, 65, false);
    rec.reset();
    hv.draw(720, 1560, &mut rec);
    print_draw("expanded", &rec);

    fh.now = 1300;
    hv.toggle_mute();
    fh.now = 1310;
    hv.toggle_dnd();
    rec.reset();
    hv.draw(720, 1560, &mut rec);
    print_draw("expanded_muted_dnd", &rec);

    /* collapsed with call_active uses the call stream */
    let mut fc = FakeHost::reset(1400);
    fc.state[STATE_VOLUME as usize] = 65;
    fc.state[STATE_VOLUME_CALL as usize] = 80;
    fc.state[STATE_VOLUME_ALARM as usize] = 0;
    fc.call_active = 1;
    let host_c = fake_host(&mut fc);
    let mut cv = Volume::with_host(host_c);
    cv.set_stream(STREAM_MEDIA, 65, true);
    rec.reset();
    cv.draw(720, 1560, &mut rec);
    print_draw("collapsed_call", &rec);

    let fail = unsafe { FAIL_COUNT };
    if fail != 0 {
        println!("FAIL {}", fail);
        std::process::exit(1);
    }
    println!("ALL PASS");
}
