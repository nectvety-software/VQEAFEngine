#![windows_subsystem = "windows"]

//! Minimal QEAF IDE shell in Rust.
//!
//! Incremental migration away from the shared VXP/MRE Python shell. It
//! discovers QEAPP projects, opens their source files in a highlighted editor,
//! saves them, and runs `qeaf.py build` in a worker thread while streaming the
//! log. It imports no VXP/MRE module.

use eframe::egui;
use std::path::{Path, PathBuf};
use std::process::Command;
use std::sync::mpsc::{channel, Receiver};

const KEYWORDS: &[&str] = &[
    "fn", "let", "mut", "if", "else", "while", "for", "loop", "return", "struct",
    "enum", "impl", "trait", "pub", "use", "mod", "match", "const", "static",
    "unsafe", "extern", "crate", "self", "Self", "in", "as", "break", "continue",
    "true", "false", "void", "int", "char", "uint8_t", "uint16_t", "uint32_t",
    "int16_t", "int32_t", "size_t", "typedef",
];

// VQEAFEngine IDE palette (matches app/theme.py + resources/dark_theme.qss).
const TEXT: egui::Color32 = egui::Color32::from_rgb(0xE6, 0xE8, 0xEC);
const MUTED: egui::Color32 = egui::Color32::from_rgb(0x8A, 0x95, 0xAD);
const ACCENT: egui::Color32 = egui::Color32::from_rgb(0x5B, 0x93, 0xFF);
const EDITOR_BG: egui::Color32 = egui::Color32::from_rgb(0x0B, 0x0E, 0x14);
const TAB_BG: egui::Color32 = egui::Color32::from_rgb(0x15, 0x1A, 0x23);
const TAB_ACTIVE: egui::Color32 = egui::Color32::from_rgb(0x1E, 0x26, 0x36);
const GUTTER: egui::Color32 = egui::Color32::from_rgb(0x64, 0x70, 0x86);
const WARN: egui::Color32 = egui::Color32::from_rgb(0xF0, 0xB8, 0x6E);
const DEFAULT_WINDOW: egui::Vec2 = egui::vec2(1200.0, 680.0);

/// Loads the Windows UI fonts so Vietnamese text and the editor match the
/// Python IDE instead of egui's default Latin-only fallback.
fn install_fonts(ctx: &egui::Context) {
    let mut fonts = egui::FontDefinitions::default();
    let mut load = |family: egui::FontFamily, name: &str, path: &str| {
        let Ok(data) = std::fs::read(path) else {
            return;
        };
        fonts
            .font_data
            .insert(name.to_string(), egui::FontData::from_owned(data));
        if let Some(list) = fonts.families.get_mut(&family) {
            list.insert(0, name.to_string());
        }
    };
    load(
        egui::FontFamily::Proportional,
        "segoe-ui",
        r"C:\Windows\Fonts\segoeui.ttf",
    );
    load(
        egui::FontFamily::Monospace,
        "consolas",
        r"C:\Windows\Fonts\consola.ttf",
    );
    ctx.set_fonts(fonts);
}

/// Asks DWM for a dark native title bar so the window chrome matches the
/// dark-only IDE, like the Python shell's custom title bar.
#[cfg(windows)]
fn enable_dark_title_bar(hwnd: isize) {
    #[link(name = "dwmapi")]
    extern "system" {
        fn DwmSetWindowAttribute(
            hwnd: isize,
            attribute: u32,
            value: *const i32,
            size: u32,
        ) -> i32;
    }
    // 20 on current Windows 10/11, 19 on older Windows 10 builds.
    let enabled: i32 = 1;
    for attribute in [20u32, 19u32] {
        unsafe {
            DwmSetWindowAttribute(
                hwnd,
                attribute,
                &enabled,
                std::mem::size_of::<i32>() as u32,
            );
        }
    }
}

fn vqeaf_dark_style(ctx: &egui::Context) {
    // The IDE is dark-only: pin the theme so the light system theme cannot
    // replace the visuals (egui 0.29 keeps one style per theme).
    ctx.set_theme(egui::ThemePreference::Dark);
    let mut style = (*ctx.style()).clone();
    let mut visuals = egui::Visuals::dark();

    let window = egui::Color32::from_rgb(0x0F, 0x11, 0x15);
    let base = egui::Color32::from_rgb(0x0B, 0x0E, 0x14);
    let button = egui::Color32::from_rgb(0x1A, 0x1F, 0x2B);
    let border = egui::Color32::from_rgb(0x2A, 0x34, 0x45);
    let hover = egui::Color32::from_rgb(0x22, 0x28, 0x36);
    let pressed = egui::Color32::from_rgb(0x15, 0x1A, 0x23);

    visuals.panel_fill = window;
    visuals.window_fill = window;
    visuals.extreme_bg_color = base;
    visuals.faint_bg_color = egui::Color32::from_rgb(0x11, 0x15, 0x1F);
    visuals.code_bg_color = base;
    visuals.override_text_color = Some(TEXT);
    visuals.hyperlink_color = ACCENT;
    visuals.selection.bg_fill = egui::Color32::from_rgb(0x27, 0x44, 0x6A);
    visuals.selection.stroke.color = egui::Color32::WHITE;
    visuals.window_stroke = egui::Stroke::new(1.0_f32, border);

    let widgets = &mut visuals.widgets;
    widgets.noninteractive.bg_fill = window;
    widgets.noninteractive.weak_bg_fill = window;
    widgets.noninteractive.bg_stroke = egui::Stroke::new(1.0_f32, border);
    widgets.noninteractive.fg_stroke.color = TEXT;
    widgets.inactive.bg_fill = button;
    widgets.inactive.weak_bg_fill = button;
    widgets.inactive.bg_stroke = egui::Stroke::new(1.0_f32, border);
    widgets.inactive.fg_stroke.color = TEXT;
    widgets.hovered.bg_fill = hover;
    widgets.hovered.weak_bg_fill = hover;
    widgets.hovered.bg_stroke =
        egui::Stroke::new(1.0_f32, egui::Color32::from_rgb(0x3A, 0x4A, 0x66));
    widgets.hovered.fg_stroke.color = egui::Color32::WHITE;
    widgets.active.bg_fill = pressed;
    widgets.active.weak_bg_fill = pressed;
    widgets.active.fg_stroke.color = egui::Color32::WHITE;
    for widget in [
        &mut widgets.noninteractive,
        &mut widgets.inactive,
        &mut widgets.hovered,
        &mut widgets.active,
        &mut widgets.open,
    ] {
        widget.rounding = egui::Rounding::same(4.0);
    }
    visuals.window_rounding = egui::Rounding::same(8.0);
    visuals.menu_rounding = egui::Rounding::same(6.0);

    style.visuals = visuals.clone();
    style.spacing.item_spacing = egui::vec2(8.0, 5.0);
    style.spacing.button_padding = egui::vec2(9.0, 4.0);
    ctx.set_style(style);
    // Also cover the light slot in case the OS theme flips at runtime.
    ctx.set_visuals_of(egui::Theme::Light, visuals);
}

/// Tool-window title, like the IDE's PanelFrame headers.
fn tool_header(ui: &mut egui::Ui, title: &str) {
    ui.label(egui::RichText::new(title).strong().color(MUTED));
}



#[derive(Clone)]
struct Project {
    name: String,
    id: String,
    version: String,
    path: PathBuf,
}

#[derive(Clone, Default)]
struct ManifestView {
    name: String,
    id: String,
    version: String,
    abi: String,
    orientation: String,
    permissions: Vec<String>,
}

enum Message {
    Log(String),
    Done(i32),
}

/// Navigation held back while the editor has unsaved changes.
#[derive(Clone, Copy)]
enum Pending {
    OpenFile(usize),
    SelectProject(usize),
}

#[derive(Clone, Copy, PartialEq)]
enum BuildConfig {
    Release,
    Debug,
    All,
}

impl BuildConfig {
    const ALL: [BuildConfig; 3] = [BuildConfig::Release, BuildConfig::Debug, BuildConfig::All];

    fn as_str(self) -> &'static str {
        match self {
            BuildConfig::Release => "release",
            BuildConfig::Debug => "debug",
            BuildConfig::All => "all",
        }
    }
}

#[derive(Clone, Copy, PartialEq)]
enum BuildTarget {
    X86_64,
    Arm64,
}

impl BuildTarget {
    const ALL: [BuildTarget; 2] = [BuildTarget::X86_64, BuildTarget::Arm64];

    fn as_str(self) -> &'static str {
        match self {
            BuildTarget::X86_64 => "x86_64",
            BuildTarget::Arm64 => "arm64",
        }
    }
}

struct App {
    root: PathBuf,
    projects: Vec<Project>,
    selected: usize,
    files: Vec<PathBuf>,
    file_selected: Option<usize>,
    filter: String,
    editor: String,
    editor_path: Option<PathBuf>,
    dirty: bool,
    pending: Option<Pending>,
    manifest: Option<ManifestView>,
    log: Vec<String>,
    rx: Option<Receiver<Message>>,
    console_tab: usize,
    started: bool,
    build_config: BuildConfig,
    build_target: BuildTarget,
}

fn projects_root() -> PathBuf {
    std::env::var("VQEAF_PROJECTS")
        .map(PathBuf::from)
        .unwrap_or_else(|_| PathBuf::from(r"C:\Users\doxuanhop\Documents\VQEAF Projects"))
}

fn json_string(text: &str, key: &str) -> Option<String> {
    let at = text.find(&format!("\"{}\"", key))?;
    let rest = &text[at + key.len() + 2..];
    let start = rest.find('"')? + 1;
    let end = rest[start..].find('"')? + start;
    Some(rest[start..end].to_string())
}

fn json_number(text: &str, key: &str) -> Option<String> {
    let at = text.find(&format!("\"{}\"", key))?;
    let rest = &text[at + key.len() + 2..];
    let start = rest.find(':')? + 1;
    let tail = &rest[start..];
    let end = tail.find([',', '}', '\n']).unwrap_or(tail.len());
    Some(tail[..end].trim().to_string())
}

fn read_manifest(project: &Project) -> Option<ManifestView> {
    let text = std::fs::read_to_string(project.path.join("manifest.json")).ok()?;
    let mut view = ManifestView {
        name: json_string(&text, "name").unwrap_or_default(),
        id: json_string(&text, "id").unwrap_or_default(),
        version: json_string(&text, "version").unwrap_or_default(),
        abi: json_number(&text, "abi_version").unwrap_or_default(),
        orientation: json_string(&text, "orientation").unwrap_or_default(),
        permissions: Vec::new(),
    };
    if let Some(at) = text.find("\"permissions\"") {
        if let Some(open) = text[at..].find('[') {
            if let Some(close) = text[at + open..].find(']') {
                let body = &text[at + open + 1..at + open + close];
                for part in body.split(',') {
                    let part = part.trim().trim_matches('"');
                    if !part.is_empty() {
                        view.permissions.push(part.to_string());
                    }
                }
            }
        }
    }
    Some(view)
}

fn scan_projects(root: &Path) -> Vec<Project> {
    let mut out = Vec::new();
    let Ok(entries) = std::fs::read_dir(root) else {
        return out;
    };
    for entry in entries.flatten() {
        let path = entry.path();
        if !path.is_dir() {
            continue;
        }
        let text = std::fs::read_to_string(path.join("project.qeapp.json"))
            .or_else(|_| std::fs::read_to_string(path.join("manifest.json")));
        let Ok(text) = text else { continue };
        let name = path
            .file_name()
            .map(|n| n.to_string_lossy().to_string())
            .unwrap_or_default();
        out.push(Project {
            name,
            id: json_string(&text, "id").unwrap_or_default(),
            version: json_string(&text, "version").unwrap_or_default(),
            path,
        });
    }
    out.sort_by(|a, b| a.name.cmp(&b.name));
    out
}

fn is_source(path: &Path) -> bool {
    matches!(
        path.extension().and_then(|e| e.to_str()),
        Some("c" | "h" | "rs" | "json" | "toml" | "md" | "py" | "txt" | "bat")
    )
}

fn walk_sources(dir: &Path, depth: usize, out: &mut Vec<PathBuf>) {
    if depth > 4 || out.len() > 400 {
        return;
    }
    let Ok(entries) = std::fs::read_dir(dir) else {
        return;
    };
    for entry in entries.flatten() {
        let path = entry.path();
        let name = path.file_name().map(|n| n.to_string_lossy().to_string()).unwrap_or_default();
        if path.is_dir() {
            if name.starts_with('.') || name == "build" || name == "target" || name == "node_modules" {
                continue;
            }
            walk_sources(&path, depth + 1, out);
        } else if is_source(&path) {
            out.push(path);
        }
    }
}

fn scan_files(root: &Path) -> Vec<PathBuf> {
    let mut out = Vec::new();
    walk_sources(root, 0, &mut out);
    out.sort();
    out
}

fn push_run(job: &mut egui::text::LayoutJob, chars: &[char], font: &egui::FontId,
             color: egui::Color32) {
    if chars.is_empty() {
        return;
    }
    let text: String = chars.iter().collect();
    job.append(&text, 0.0, egui::TextFormat { font_id: font.clone(), color, ..Default::default() });
}

fn highlight_text(ui: &egui::Ui, text: &str) -> std::sync::Arc<egui::Galley> {
    use egui::text::LayoutJob;
    let mut job = LayoutJob::default();
    let font = egui::FontId::monospace(13.0);
    let plain = egui::Color32::from_rgb(0xC7, 0xD0, 0xE0);
    let keyword = egui::Color32::from_rgb(0xC7, 0x92, 0xEA);
    let comment = egui::Color32::from_rgb(0x6A, 0x73, 0x7D);
    let string = egui::Color32::from_rgb(0xC3, 0xE8, 0x8D);
    let number = egui::Color32::from_rgb(0xF7, 0x8C, 0x6C);
    let preprocessor = egui::Color32::from_rgb(0xF0, 0x71, 0x78);

    for line in text.split_inclusive('\n') {
        let chars: Vec<char> = line.chars().collect();
        let mut i = 0;
        while i < chars.len() {
            let start = i;
            let c = chars[i];
            if c == '/' && i + 1 < chars.len() && chars[i + 1] == '/' {
                while i < chars.len() && chars[i] != '\n' {
                    i += 1;
                }
                push_run(&mut job, &chars[start..i], &font, comment);
            } else if c == '#' {
                while i < chars.len() && chars[i] != '\n' {
                    i += 1;
                }
                push_run(&mut job, &chars[start..i], &font, preprocessor);
            } else if c == '"' {
                i += 1;
                while i < chars.len() && chars[i] != '"' && chars[i] != '\n' {
                    i += 1;
                }
                if i < chars.len() && chars[i] == '"' {
                    i += 1;
                }
                push_run(&mut job, &chars[start..i], &font, string);
            } else if c.is_ascii_digit() {
                while i < chars.len() && (chars[i].is_ascii_alphanumeric() || chars[i] == '.') {
                    i += 1;
                }
                push_run(&mut job, &chars[start..i], &font, number);
            } else if c.is_alphabetic() || c == '_' {
                while i < chars.len() && (chars[i].is_alphanumeric() || chars[i] == '_') {
                    i += 1;
                }
                let word: String = chars[start..i].iter().collect();
                let color = if KEYWORDS.contains(&word.as_str()) { keyword } else { plain };
                push_run(&mut job, &chars[start..i], &font, color);
            } else {
                i += 1;
                push_run(&mut job, &chars[start..i], &font, plain);
            }
        }
    }
    ui.fonts(|fonts| fonts.layout_job(job))
}

impl App {
    fn refresh(&mut self) {
        self.projects = scan_projects(&self.root);
        if self.selected >= self.projects.len() {
            self.selected = 0;
        }
        self.load_files();
    }

    fn load_files(&mut self) {
        let project = self.projects.get(self.selected).cloned();
        self.files = project.as_ref().map(|p| scan_files(&p.path)).unwrap_or_default();
        self.manifest = project.as_ref().and_then(read_manifest);
        self.file_selected = None;
    }

    fn open_file(&mut self, index: usize) {
        if self.dirty && self.editor_path.is_some() {
            self.pending = Some(Pending::OpenFile(index));
            return;
        }
        self.open_file_now(index);
    }

    fn open_file_now(&mut self, index: usize) {
        let Some(path) = self.files.get(index).cloned() else {
            return;
        };
        if let Ok(text) = std::fs::read_to_string(&path) {
            self.editor = text;
            self.editor_path = Some(path);
            self.file_selected = Some(index);
            self.dirty = false;
        }
    }

    fn select_project(&mut self, index: usize) {
        if self.dirty && self.editor_path.is_some() {
            self.pending = Some(Pending::SelectProject(index));
            return;
        }
        self.select_project_now(index);
    }

    fn select_project_now(&mut self, index: usize) {
        self.selected = index;
        self.load_files();
        self.editor.clear();
        self.editor_path = None;
        self.dirty = false;
    }

    /// Applies the navigation held back by unsaved changes, saving first when
    /// asked to. A failed save keeps the pending action so nothing is lost.
    fn resolve_pending(&mut self, save: bool) {
        let Some(pending) = self.pending.take() else {
            return;
        };
        if save {
            self.save();
            if self.dirty {
                self.pending = Some(pending);
                return;
            }
        } else {
            self.dirty = false;
        }
        match pending {
            Pending::OpenFile(index) => self.open_file_now(index),
            Pending::SelectProject(index) => self.select_project_now(index),
        }
    }

    fn save(&mut self) {
        let Some(path) = self.editor_path.clone() else {
            return;
        };
        if std::fs::write(&path, &self.editor).is_ok() {
            self.dirty = false;
            self.log.push(format!("saved {}", path.display()));
        }
    }

    fn build(&mut self) {
        if self.rx.is_some() {
            return;
        }
        let Some(project) = self.projects.get(self.selected).cloned() else {
            return;
        };
        let config = self.build_config.as_str();
        let target = self.build_target.as_str();
        let (tx, rx) = channel();
        self.rx = Some(rx);
        self.log.clear();
        std::thread::spawn(move || {
            let sdk = std::env::var("VQEAF_SDK").unwrap_or_else(|_| {
                r"D:\desktop-webapps\VQEAFEngine\sdk\cli\qeaf.py".to_string()
            });
            let python = std::env::var("VQEAF_PYTHON").unwrap_or_else(|_| {
                r"D:\desktop-webapps\VQEAFEngine\.venv\Scripts\python.exe".to_string()
            });
            let command = format!(
                "{} {} build {} --config {} --target {}",
                python,
                sdk,
                project.path.display(),
                config,
                target
            );
            let _ = tx.send(Message::Log(format!("$ {}", command)));
            let output = Command::new(&python)
                .arg(&sdk)
                .arg("build")
                .arg(&project.path)
                .arg("--config")
                .arg(config)
                .arg("--target")
                .arg(target)
                .output();
            match output {
                Ok(output) => {
                    let stdout = String::from_utf8_lossy(&output.stdout);
                    let stderr = String::from_utf8_lossy(&output.stderr);
                    for line in stdout.lines().chain(stderr.lines()) {
                        let _ = tx.send(Message::Log(line.to_string()));
                    }
                    let _ = tx.send(Message::Done(output.status.code().unwrap_or(-1)));
                }
                Err(error) => {
                    let _ = tx.send(Message::Log(error.to_string()));
                    let _ = tx.send(Message::Done(-1));
                }
            }
        });
    }

    fn drain_messages(&mut self, ctx: &egui::Context) {
        if let Some(rx) = self.rx.take() {
            let mut keep = true;
            while let Ok(message) = rx.try_recv() {
                match message {
                    Message::Log(line) => self.log.push(line),
                    Message::Done(code) => {
                        self.log.push(format!("exit {}", code));
                        keep = false;
                    }
                }
            }
            if keep {
                self.rx = Some(rx);
                ctx.request_repaint_after(std::time::Duration::from_millis(100));
            }
        }
    }
}

impl eframe::App for App {
    fn update(&mut self, ctx: &egui::Context, _frame: &mut eframe::Frame) {
        self.drain_messages(ctx);

        // Center the window once the monitor size is known, so it never hangs
        // off the bottom of the screen on scaled displays.
        if !self.started {
            self.started = true;
            if let Some(monitor) = ctx.input(|i| i.viewport().monitor_size) {
                let outer = DEFAULT_WINDOW + egui::vec2(0.0, 30.0);
                let position = ((monitor - outer) / 2.0).max(egui::Vec2::ZERO);
                ctx.send_viewport_cmd(egui::ViewportCommand::OuterPosition(position.to_pos2()));
            }
        }

        if ctx.input(|i| i.modifiers.command && i.key_pressed(egui::Key::S)) {
            self.save();
        }
        if ctx.input(|i| i.modifiers.command && i.key_pressed(egui::Key::B)) {
            self.build();
        }

        egui::TopBottomPanel::top("menu").show(ctx, |ui| {
            egui::menu::bar(ui, |ui| {
                ui.menu_button("File", |ui| {
                    if ui.button("Refresh project list").clicked() {
                        self.refresh();
                        ui.close_menu();
                    }
                    ui.separator();
                    if ui.button("Exit").clicked() {
                        ctx.send_viewport_cmd(egui::ViewportCommand::Close);
                    }
                });
                ui.menu_button("Build", |ui| {
                    if ui.button("Build project  (Ctrl+B)").clicked() {
                        self.build();
                        ui.close_menu();
                    }
                });
                ui.menu_button("Help", |ui| {
                    ui.label("VQEAF IDE - QEAF native app IDE shell");
                });
            });
        });

        egui::TopBottomPanel::top("toolbar")
            .frame(egui::Frame::side_top_panel(&ctx.style()).fill(TAB_BG))
            .show(ctx, |ui| {
            ui.horizontal(|ui| {
                let building = self.rx.is_some();
                let mut picked = None;
                egui::ComboBox::from_id_salt("project-select")
                    .selected_text(
                        self.projects
                            .get(self.selected)
                            .map(|p| p.name.as_str())
                            .unwrap_or("No project"),
                    )
                    .width(180.0)
                    .show_ui(ui, |ui| {
                        for (index, project) in self.projects.iter().enumerate() {
                            if ui
                                .selectable_label(self.selected == index, &project.name)
                                .on_hover_text(format!(
                                    "{} {}\n{}",
                                    project.id,
                                    project.version,
                                    project.path.display()
                                ))
                                .clicked()
                            {
                                picked = Some(index);
                            }
                        }
                    });
                if let Some(index) = picked {
                    self.select_project(index);
                }
                ui.separator();
                ui.label("Config");
                egui::ComboBox::from_id_salt("build-config")
                    .selected_text(self.build_config.as_str())
                    .width(90.0)
                    .show_ui(ui, |ui| {
                        for config in BuildConfig::ALL {
                            ui.selectable_value(&mut self.build_config, config, config.as_str());
                        }
                    });
                ui.label("Target");
                egui::ComboBox::from_id_salt("build-target")
                    .selected_text(self.build_target.as_str())
                    .width(90.0)
                    .show_ui(ui, |ui| {
                        for target in BuildTarget::ALL {
                            ui.selectable_value(&mut self.build_target, target, target.as_str());
                        }
                    });
                if ui
                    .add_enabled(!building, egui::Button::new("Build"))
                    .on_hover_text("Ctrl+B")
                    .clicked()
                {
                    self.build();
                }
                if building {
                    ui.spinner();
                    ui.label("building...");
                }
                ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                    if ui.button("Refresh").clicked() {
                        self.refresh();
                    }
                });
            });
        });

        egui::TopBottomPanel::bottom("status").show(ctx, |ui| {
            ui.horizontal(|ui| {
                ui.label(egui::RichText::new("VQEAFEngine IDE").small().color(MUTED));
                if let Some(project) = self.projects.get(self.selected) {
                    ui.separator();
                    ui.label(
                        egui::RichText::new(project.path.display().to_string())
                            .small()
                            .color(MUTED),
                    );
                }
                ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                    let state = if self.rx.is_some() { "Building" } else { "Ready" };
                    ui.label(egui::RichText::new(state).small().color(MUTED));
                    if self.dirty {
                        ui.label(egui::RichText::new("Modified").small().color(WARN));
                    }
                });
            });
        });

        egui::SidePanel::left("project")
            .resizable(true)
            .default_width(250.0)
            .show(ctx, |ui| {
                tool_header(ui, "Tệp dự án");
                ui.add(
                    egui::TextEdit::singleline(&mut self.filter)
                        .hint_text("Lọc tệp...")
                        .desired_width(f32::INFINITY),
                );
                let needle = self.filter.to_lowercase();
                let mut clicked = None;
                egui::ScrollArea::vertical()
                    .id_salt("files-scroll")
                    .auto_shrink([false, false])
                    .show(ui, |ui| {
                        for (index, path) in self.files.iter().enumerate() {
                            let relative = self
                                .projects
                                .get(self.selected)
                                .and_then(|p| path.strip_prefix(&p.path).ok())
                                .unwrap_or(path);
                            let label = relative.display().to_string();
                            if !needle.is_empty() && !label.to_lowercase().contains(&needle) {
                                continue;
                            }
                            if ui
                                .selectable_label(self.file_selected == Some(index), label)
                                .clicked()
                            {
                                clicked = Some(index);
                            }
                        }
                    });
                if let Some(index) = clicked {
                    self.open_file(index);
                }
            });

        egui::SidePanel::right("info")
            .resizable(true)
            .default_width(220.0)
            .show(ctx, |ui| {
                tool_header(ui, "PROJECT INFO");
                match &self.manifest {
                    Some(manifest) => {
                        ui.label(egui::RichText::new(&manifest.name).strong());
                        ui.label(
                            egui::RichText::new(format!(
                                "{} {}",
                                manifest.id, manifest.version
                            ))
                            .small(),
                        );
                        ui.separator();
                        ui.label(format!("ABI {}", manifest.abi));
                        ui.label(format!("Orientation: {}", manifest.orientation));
                        if !manifest.permissions.is_empty() {
                            ui.separator();
                            ui.label(egui::RichText::new("Permissions").small().strong());
                            for permission in &manifest.permissions {
                                ui.label(egui::RichText::new(permission).small());
                            }
                        }
                    }
                    None => {
                        ui.label(egui::RichText::new("No manifest loaded").weak());
                    }
                }
            });

        egui::CentralPanel::default()
            .frame(egui::Frame::central_panel(&ctx.style()).fill(EDITOR_BG))
            .show(ctx, |ui| {
            // Bottom console of the center column, like the Python IDE's
            // Console / Problems tool window.
            egui::TopBottomPanel::bottom("console")
                .resizable(true)
                .default_height(170.0)
                .show_inside(ui, |ui| {
                    ui.horizontal(|ui| {
                        ui.selectable_value(&mut self.console_tab, 0, "Console");
                        ui.selectable_value(&mut self.console_tab, 1, "Problems");
                        ui.with_layout(
                            egui::Layout::right_to_left(egui::Align::Center),
                            |ui| {
                                if ui.small_button("Clear").clicked() {
                                    self.log.clear();
                                }
                            },
                        );
                    });
                    ui.separator();
                    egui::ScrollArea::vertical()
                        .auto_shrink([false, false])
                        .stick_to_bottom(true)
                        .show(ui, |ui| {
                            if self.console_tab == 0 {
                                for line in &self.log {
                                    ui.monospace(line);
                                }
                            } else {
                                let mut found = false;
                                for line in &self.log {
                                    let lower = line.to_lowercase();
                                    if lower.contains("error") || lower.contains("warning") {
                                        ui.monospace(line);
                                        found = true;
                                    }
                                }
                                if !found {
                                    ui.label(egui::RichText::new("No problems").weak());
                                }
                            }
                        });
                });

            if self.pending.is_some() {
                ui.horizontal(|ui| {
                    ui.colored_label(WARN, "Unsaved changes");
                    if ui.button("Save and continue").clicked() {
                        self.resolve_pending(true);
                    }
                    if ui.button("Discard").clicked() {
                        self.resolve_pending(false);
                    }
                    if ui.button("Cancel").clicked() {
                        self.pending = None;
                    }
                });
                ui.separator();
            }

            if self.editor_path.is_some() {
                let name = self
                    .editor_path
                    .as_ref()
                    .and_then(|p| p.file_name())
                    .map(|n| n.to_string_lossy().to_string())
                    .unwrap_or_default();
                ui.horizontal(|ui| {
                    egui::Frame::none()
                        .fill(TAB_ACTIVE)
                        .inner_margin(egui::Margin::symmetric(10.0, 4.0))
                        .show(ui, |ui| {
                            ui.horizontal(|ui| {
                                ui.monospace(&name);
                                if self.dirty {
                                    ui.label(egui::RichText::new("●").color(WARN).small());
                                }
                            });
                        });
                    ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                        if ui.add_enabled(self.dirty, egui::Button::new("Save")).clicked() {
                            self.save();
                        }
                    });
                });
                ui.separator();

                let mut layouter =
                    |ui: &egui::Ui, text: &str, _wrap_width: f32| highlight_text(ui, text);
                egui::ScrollArea::both()
                    .auto_shrink([false, false])
                    .show(ui, |ui| {
                        ui.horizontal_top(|ui| {
                            let lines = self.editor.lines().count().max(1);
                            let numbers: String =
                                (1..=lines).map(|n| format!("{:>4}\n", n)).collect();
                            egui::Frame::none()
                                .inner_margin(egui::Margin::symmetric(4.0, 2.0))
                                .show(ui, |ui| {
                                    ui.label(
                                        egui::RichText::new(numbers)
                                            .monospace()
                                            .color(GUTTER),
                                    );
                                });
                            let response = ui.add(
                                egui::TextEdit::multiline(&mut self.editor)
                                    .font(egui::TextStyle::Monospace)
                                    .code_editor()
                                    .frame(false)
                                    .desired_width(f32::INFINITY)
                                    .desired_rows(30)
                                    .margin(egui::Margin::symmetric(4.0, 2.0))
                                    .layouter(&mut layouter),
                            );
                            if response.changed() {
                                self.dirty = true;
                            }
                        });
                    });
            } else {
                ui.centered_and_justified(|ui| {
                    ui.label(
                        egui::RichText::new(
                            "Open a file from the Project panel to start editing",
                        )
                        .weak(),
                    );
                });
            }
        });
    }
}

fn main() -> eframe::Result<()> {
    let mut app = App {
        root: projects_root(),
        projects: Vec::new(),
        selected: 0,
        files: Vec::new(),
        file_selected: None,
        filter: String::new(),
        editor: String::new(),
        editor_path: None,
        dirty: false,
        pending: None,
        manifest: None,
        log: Vec::new(),
        rx: None,
        console_tab: 0,
        started: false,
        build_config: BuildConfig::Release,
        build_target: BuildTarget::X86_64,
    };
    app.refresh();
    let options = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default()
            .with_inner_size(DEFAULT_WINDOW)
            .with_min_inner_size([760.0, 520.0]),
        ..Default::default()
    };
    eframe::run_native(
        "VQEAF IDE",
        options,
        Box::new(|cc| {
            install_fonts(&cc.egui_ctx);
            vqeaf_dark_style(&cc.egui_ctx);
            #[cfg(windows)]
            if let Ok(handle) = raw_window_handle::HasWindowHandle::window_handle(cc) {
                if let raw_window_handle::RawWindowHandle::Win32(win32) = handle.as_raw() {
                    enable_dark_title_bar(win32.hwnd.get());
                }
            }
            Ok(Box::new(app))
        }),
    )
}
