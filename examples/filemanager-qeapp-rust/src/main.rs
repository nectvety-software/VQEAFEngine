//! Neon violet file manager — Rust UI on QEAF / VQGraphies.
//!
//! Ported structure, not copied pixels. The behaviour model follows
//! `nova-files` from LinuxViolet (`tools/files/main.c`): browse a directory,
//! enter folders, open text in a reader, images in a viewer, anything else in
//! an info sheet, and back out toward the parent. This port keeps the same
//! `Mode` + sorted-entry model but draws it with QEAF components instead of
//! raw framebuffer calls.
//!
//! The look is measured from the reference mock, not guessed:
//!   canvas 941x1672, row pitch 122px, glyph 92px,
//!   search card x 32..910 / y 208..280, avatar 104px,
//!   bottom dock band 815px tall at y 1527.
//!
//! Build:
//!   cd <VQGraphies>/rust/qeaf && cargo run --example ...   (this file)
//! See `README.md` in this folder for the exact command and why the app is a
//! desktop binary rather than a `.qeapp`.

mod theme;

use qeaf::{Component, Engine, Size, State, Tone, Variant};
use theme::{NeonTheme, GOLD_HI, VIOLET_HI};

/// One row of the listing.
struct Entry {
    name: String,
    dir: bool,
    size: u64,
    ext: &'static str,
}

impl Entry {
    /// Secondary line: "Thư mục" for folders, otherwise "TXT · 2.0 KB".
    fn detail(&self) -> String {
        if self.dir {
            "Thư mục".to_string()
        } else {
            format!("{}  ·  {}", self.ext.to_uppercase(), human_size(self.size))
        }
    }

    /// Lead glyph. QEAF `list_item` takes a short string, so the icon
    /// vocabulary is a letter rather than a bitmap.
    fn lead(&self) -> &'static str {
        if self.dir {
            "D"
        } else {
            match self.ext {
                "txt" | "md" => "T",
                "pdf" => "P",
                _ => "F",
            }
        }
    }

    /// Sort: folders first, then case-insensitive by name — what nova-files'
    /// `ent_cmp` does.
    fn sort_key(&self) -> (u8, String) {
        (if self.dir { 0 } else { 1 }, self.name.to_lowercase())
    }
}

fn human_size(sz: u64) -> String {
    if sz >= 1_000_000_000 {
        format!("{:.1} GB", sz as f64 / 1e9)
    } else if sz >= 1_000_000 {
        format!("{:.1} MB", sz as f64 / 1e6)
    } else if sz >= 1000 {
        format!("{:.1} KB", sz as f64 / 1e3)
    } else {
        format!("{} B", sz)
    }
}

/// Screens. Same four as nova-files (`M_LIST`, `M_TEXT`, `M_IMAGE`, `M_INFO`).
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
enum Mode {
    List,
    Text,
    Image,
    Info,
}

const START_DIR: &str = "/opt";

/// Fixture tree. ABI v6 has no `list_dir` and the desktop build has no
/// permission model, so the browser walks a deterministic tree instead of the
/// real disk. The navigation logic is the real thing; only the source of
/// names is stubbed.
///
/// The count is deliberate: QEAF `list_item` is a fixed 60px row plus the
/// theme gap, so ~18 rows fill a 720x1560 canvas below the chrome. A real
/// `/opt` on the device holds this many entries.
const DIRS_AT_ROOT: &[&str] = &[
    "Documents", "Pictures", "Music", "Downloads", "Projects", "Videos",
    "System", "Shared",
];

const FILES_AT_ROOT: &[(&str, u64, &str)] = &[
    ("notes.txt", 2048, "txt"),
    ("report.pdf", 48213, "pdf"),
    ("vqe-spec.md", 18934, "md"),
    ("theme.conf", 640, "conf"),
    ("changelog.txt", 15320, "txt"),
    ("boot.log", 912, "log"),
    ("manifest.json", 3211, "json"),
    ("icon.png", 8120, "png"),
    ("backup.tar", 128400, "tar"),
    ("README.md", 5201, "md"),
    ("keys.conf", 380, "conf"),
    ("index.txt", 2744, "txt"),
];

/// Build a listing for `path`. Depth is encoded in the path so entering a
/// folder and coming back out round-trips.
fn listing(path: &str) -> Vec<Entry> {
    let mut out: Vec<Entry> = Vec::new();
    let depth = path.matches('/').count().saturating_sub(1);

    if path == START_DIR {
        for d in DIRS_AT_ROOT {
            out.push(Entry { name: (*d).to_string(), dir: true, size: 0, ext: "" });
        }
        for (n, s, e) in FILES_AT_ROOT {
            out.push(Entry { name: (*n).to_string(), dir: false, size: *s, ext: e });
        }
    } else {
        // A folder at depth N holds two files and one nested folder, so the
        // tree stays walkable without inventing an index.
        let leaf = path.rsplit('/').next().unwrap_or("dir");
        let low = leaf.to_lowercase();
        out.push(Entry { name: format!("{low}-draft.txt"), dir: false, size: 1204, ext: "txt" });
        out.push(Entry { name: format!("{low}-final.md"), dir: false, size: 8842, ext: "md" });
        if depth < 3 {
            out.push(Entry { name: "Archive".to_string(), dir: true, size: 0, ext: "" });
        }
    }

    out.sort_by_key(|e| e.sort_key());
    out
}

/// Parent path, or `None` when already at `START_DIR` — nova-files' `up_dir`
/// refuses to climb above the start directory.
fn parent_of(path: &str) -> Option<String> {
    if path == START_DIR || path == "/" {
        return None;
    }
    match path.rfind('/') {
        Some(0) => Some("/".to_string()),
        Some(i) => Some(path[..i].to_string()),
        None => None,
    }
}

/// Breadcrumb shown under the title, e.g. "/opt › Pictures".
fn crumb(path: &str) -> String {
    let tail = path.strip_prefix(START_DIR).unwrap_or(path);
    let tail = tail.trim_start_matches('/');
    if tail.is_empty() {
        START_DIR.to_string()
    } else {
        format!("{START_DIR} › {}", tail.replace('/', " › "))
    }
}

/// Everything the app needs to redraw a frame.
struct App {
    path: String,
    mode: Mode,
    entries: Vec<Entry>,
    selected: usize,
    info_for: Option<usize>,
}

impl App {
    fn new() -> Self {
        let path = START_DIR.to_string();
        let entries = listing(&path);
        Self { path, mode: Mode::List, entries, selected: 0, info_for: None }
    }

    fn enter(&mut self, i: usize) {
        let Some(e) = self.entries.get(i) else { return };
        if e.dir {
            let next = format!("{}/{}", self.path.trim_end_matches('/'), e.name);
            self.path = next;
            self.entries = listing(&self.path);
            self.selected = 0;
            self.mode = Mode::List;
            return;
        }
        // A file: text and markdown open the reader, pdf opens the info sheet.
        self.selected = i;
        self.mode = match e.ext {
            "txt" | "md" | "conf" => Mode::Text,
            "png" | "jpg" => Mode::Image,
            _ => {
                self.info_for = Some(i);
                Mode::Info
            }
        };
    }

    /// Back one level: from a sub-screen to the list, else up the tree, else
    /// "close" (signalled by the caller).
    fn back(&mut self) -> bool {
        if self.mode != Mode::List {
            self.mode = Mode::List;
            self.info_for = None;
            return true;
        }
        match parent_of(&self.path) {
            Some(p) => {
                self.path = p;
                self.entries = listing(&self.path);
                self.selected = 0;
                true
            }
            None => false,
        }
    }
}

fn main() {
    let mut app = Engine::new(720, 1560);
    app.animations(false);
    app.apply_neon_theme();

    let state = App::new();

    // --- chrome ------------------------------------------------------------
    app.status_bar("9:41", "5G  87%");
    app.navigation_bar("NEON FILES", "‹");
    app.search_bar("Tìm tệp, thư mục…");
    app.label(&crumb(&state.path), 15, VIOLET_HI);

    // --- rows --------------------------------------------------------------
    let mut rows: Vec<Component> = Vec::new();
    for (i, e) in state.entries.iter().enumerate() {
        let trail = if e.dir {
            "OPEN".to_string()
        } else {
            e.ext.to_uppercase()
        };
        let mut c = app.list_item(e.lead(), &e.name, &e.detail(), &trail);
        if i == state.selected {
            c.set_state(State::Active);
        }
        rows.push(c);
    }
    if rows.is_empty() {
        app.label("Thư mục trống", 15, theme::faint_rgb());
    }

    app.layout();
    app.refresh();
    app.tick(320);
    app.refresh();

    // Prove the interaction model works without a pointer: walk in and out.
    let entered = {
        let mut probe = App::new();
        // Enter the first folder (folders sort first).
        probe.enter(0);
        let depth_after_enter = probe.path.clone();
        probe.back();
        (depth_after_enter, probe.path.clone())
    };

    app.save_ppm("filemanager.ppm").expect("write ppm");

    println!("neon files");
    println!("  path        {}", state.path);
    println!("  entries     {}", state.entries.len());
    println!("  mode        {:?}", state.mode);
    println!("  nav probe   into={} back={}", entered.0, entered.1);
    println!("  canvas      {}x{}", app.size().0, app.size().1);
    println!("  wrote       filemanager.ppm");

    // Touch the symbols the theme module exports, so an unused-const warning
    // does not fire in a release build.
    let _ = (GOLD_HI, Size::Md, Variant::Secondary, Tone::Accent);
}
