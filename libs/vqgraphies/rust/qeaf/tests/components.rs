//! Handle and render tests for the safe wrapper.

use qeaf::{Engine, Size, State, Tone, Variant, CANVAS, NEGATIVE, TEXT};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::Arc;

#[test]
fn every_component_builds_a_root() {
    let app = Engine::new(480, 800);
    app.animations(false);

    let button = app.button("Save", Variant::Primary, Size::Md);
    assert!(button.node().is_valid());

    let icon = app.icon_button("+", Variant::Secondary, Size::Sm);
    assert!(icon.node().is_valid());

    let card = app.card("Card");
    assert!(card.body().is_some());
    card.body().unwrap().label("body", 13, TEXT);

    let panel = app.panel("Panel");
    assert!(panel.body().is_some());

    let dialog = app.dialog("Title", "Message");
    assert!(dialog.body().is_some());

    let sheet = app.bottom_sheet("Sheet");
    assert!(sheet.body().is_some());

    let nav = app.navigation_bar("Home", "<");
    assert!(nav.body().is_some());

    assert!(app.status_bar("9:41", "5G").node().is_valid());

    let slider = app.slider("CPU", 0, 100, 50);
    assert!(slider.field().is_some());

    let sw = app.switch("Auto", true);
    assert!(sw.field().is_some());

    let cb = app.checkbox("Agree", false);
    assert!(cb.field().is_some());

    let progress = app.progress("Disk", 0, 100, 40, Tone::Caution);
    assert!(progress.field().is_some());

    assert!(app.notification("Saved", "Done", Tone::Positive)
        .node().is_valid());

    assert!(app.widget("Requests", "48k", "+12%").node().is_valid());

    assert!(app.app_icon("F", "Files", Tone::Accent, Size::Sm)
        .node().is_valid());

    let search = app.search_bar("Search");
    assert!(search.field().is_some());

    assert!(app.list_item("AK", "Ada", "Design", "Owner")
        .node().is_valid());

    let menu = app.context_menu(40, 200);
    assert!(menu.body().is_some());
}

#[test]
fn handles_accept_state_and_setters() {
    let app = Engine::new(480, 800);
    app.animations(false);

    let mut button = app.button("Save", Variant::Primary, Size::Md);
    button.set_state(State::Active);
    button.set_state(State::Focused);
    button.set_state(State::Pressed);
    button.set_state(State::Disabled);
    button.set_state(State::Normal);
    button.width(180);
    button.height(50);
    button.grow(true);

    let mut slider = app.slider("CPU", 0, 100, 50);
    slider.slider_set(80);
    let mut sw = app.switch("Auto", true);
    sw.switch_set(false);
    let mut cb = app.checkbox("Agree", false);
    cb.checkbox_set(true);
    let mut progress = app.progress("Disk", 0, 100, 40, Tone::Accent);
    progress.progress_set(90);

    let mut dialog = app.dialog("Title", "Message");
    dialog.dialog_action("Keep", Variant::Secondary);
    dialog.close();

    let mut sheet = app.bottom_sheet("Sheet");
    sheet.close();

    let mut menu = app.context_menu(20, 20);
    menu.menu_item("Open", Tone::Neutral);
    menu.menu_item("Delete", Tone::Negative);
    menu.close();

    let mut note = app.notification("Saved", "Done", Tone::Positive);
    note.close();
}

#[test]
fn path_renders_its_fill_pixel() {
    let mut app = Engine::new(120, 120);
    app.animations(false);
    app.theme(false);

    let page = app.page();
    let path = page.path("M0 0 L100 0 L100 100 L0 100 Z", 100, 100,
                         NEGATIVE)
        .expect("path node");
    path.size(40, 40);

    app.layout();
    app.refresh();

    assert_eq!(app.pixel(44, 44), Some(NEGATIVE));
    assert_eq!(app.pixel(2, 2), Some(CANVAS));
}

#[test]
fn text_renders_with_the_font_fallback() {
    let mut app = Engine::new(200, 80);
    app.animations(false);
    app.theme(false);
    app.label("HELLO", 24, TEXT);

    app.layout();
    app.refresh();

    let ink = app.frame().iter().filter(|px| **px != CANVAS).count();
    assert!(ink > 20, "expected text pixels, got {ink}");
}

#[test]
fn tap_callback_runs() {
    let app = Engine::new(120, 80);
    app.animations(false);
    let mut button = app.button("Tap", Variant::Primary, Size::Sm);
    let fired = Arc::new(AtomicBool::new(false));
    let fired2 = fired.clone();
    button.on_tap(move || fired2.store(true, Ordering::SeqCst));
    button.tap();
    assert!(fired.load(Ordering::SeqCst));
}
