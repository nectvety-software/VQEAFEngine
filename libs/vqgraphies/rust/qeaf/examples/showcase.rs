//! Renders a page from Rust and writes it as a PPM image.

use qeaf::{Engine, Size, State, Tone, Variant, ACCENT, CAUTION, MUTED,
           NEGATIVE, POSITIVE, TEXT};

fn main() {
    let mut app = Engine::new(760, 1600);
    app.animations(false);
    app.theme(false);

    app.status_bar("9:41", "5G  100%");
    app.navigation_bar("RUST ON VQE", "<");
    app.label("QEAF components from Rust", 22, TEXT);

    let page = app.page();
    let _row = page.row_container(8).expect("row");
    app.button("Primary", Variant::Primary, Size::Md);
    let _ = app.button("Secondary", Variant::Secondary, Size::Md);
    let _ = app.button("Danger", Variant::Danger, Size::Md);
    let _ = app.icon_button("+", Variant::Secondary, Size::Md);
    let mut states = app.button("Active", Variant::Secondary, Size::Md);
    states.set_state(State::Active);

    app.search_bar("Search from Rust");

    let card = app.card("Card from Rust");
    if let Some(body) = card.body() {
        body.label("This card and its labels come from the Rust wrapper.",
                   13, MUTED);
    }

    let panel = app.panel("TEAM");
    if let Some(body) = panel.body() {
        let _ = body.label("Rust keeps the page alive; C lays it out.", 13,
                           MUTED);
    }
    app.list_item("RS", "Ada Kim", "Rust bindings", "Owner");
    app.list_item("C", "Tom Sato", "VQE engine", "On call");

    app.widget("Requests", "48.2k", "+12% this week");
    app.app_icon("F", "Files", Tone::Accent, Size::Sm);
    app.slider("CPU share", 0, 100, 72);
    app.switch("Auto scale", true);
    app.checkbox("Roll back on failure", true);
    app.progress("Disk used", 0, 100, 64, Tone::Caution);
    app.notification("Built with Rust", "The safe wrapper calls the C library.",
                     Tone::Positive);

    let page = app.page();
    let icons = page.row_container(16).expect("icon row");
    if let Some(n) = icons.path(
        "M12 2 L15 9 L22 9 L16 14 L19 21 L12 17 L5 21 L8 14 L2 9 L9 9 Z",
        24, 24, CAUTION,
    ) {
        n.size(40, 40);
    }
    if let Some(n) = icons.path(
        "M13 2 L4 14 L11 14 L10 22 L20 9 L13 9 Z", 24, 24, ACCENT,
    ) {
        n.size(40, 40);
    }
    if let Some(n) = icons.path(
        "M12 21 C4 15 2 9 6 5 C9 2 12 5 12 7 C12 5 15 2 18 5 C22 9 20 15 12 21 Z",
        24, 24, NEGATIVE,
    ) {
        n.size(40, 40);
    }
    let _ = (MUTED, POSITIVE);

    app.layout();
    app.refresh();
    app.tick(400);
    app.refresh();
    app.save_ppm("../../out/qeaf-rust.ppm").expect("write ppm");
    println!("wrote out/qeaf-rust.ppm ({}x{})", app.size().0, app.size().1);
}
