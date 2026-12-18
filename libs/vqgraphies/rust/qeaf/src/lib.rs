//! Safe Rust wrapper for the LinuxViolet QEAF library and the VQE engine.
//!
//! The C library owns layout and drawing. This crate owns the framebuffer,
//! keeps the page alive, and gives typed handles for the 18 components.
//!
//! ```no_run
//! use qeaf::{Engine, Size, Variant};
//! let mut app = Engine::new(480, 640);
//! let card = app.card("Hello");
//! if let Some(body) = card.body() {
//!     body.label("Rust on VQE", 15, qeaf::TEXT);
//! }
//! app.button("Save", Variant::Primary, Size::Md);
//! app.refresh();
//! app.save_ppm("hello.ppm").unwrap();
//! ```

use std::ffi::CString;
use std::marker::PhantomData;
use std::os::raw::{c_char, c_int, c_void};
use std::path::Path;
use std::ptr::NonNull;

#[repr(C)]
struct VqeNode {
    _private: [u8; 0],
}

#[repr(C)]
struct VqeDisplay {
    _private: [u8; 0],
}

#[repr(C)]
struct QeafHandle {
    _private: [u8; 0],
}

extern "C" {
    fn vqe_display_create(w: i32, h: i32, fb: *mut u32) -> *mut VqeDisplay;
    fn vqe_display_free(d: *mut VqeDisplay);
    fn vqe_display_set_root(d: *mut VqeDisplay, root: *mut VqeNode);
    fn vqe_display_refresh(d: *mut VqeDisplay);
    fn vqe_layout(root: *mut VqeNode, w: i32, h: i32);
    fn vqe_tick(ms: u32);
    fn vqe_node_delete(n: *mut VqeNode);

    fn qeaf_rs_theme(dark: bool);
    fn qeaf_rs_font_dir(dir: *const c_char);
    fn qeaf_rs_animations(on: bool);
    fn qeaf_rs_page(w: i32, h: i32) -> *mut VqeNode;
    fn qeaf_rs_label(parent: *mut VqeNode, text: *const c_char, px: c_int,
                     rgb: u32) -> *mut VqeNode;
    fn qeaf_rs_path(parent: *mut VqeNode, svg: *const c_char, vw: i32,
                    vh: i32, rgb: u32) -> *mut VqeNode;
    fn qeaf_rs_node(parent: *mut VqeNode) -> *mut VqeNode;
    fn qeaf_rs_node_size(n: *mut VqeNode, w: i32, h: i32);
    fn qeaf_rs_node_pad(n: *mut VqeNode, pad: i16);
    fn qeaf_rs_node_bg(n: *mut VqeNode, rgb: u32);
    fn qeaf_rs_node_column(n: *mut VqeNode, gap: i16);
    fn qeaf_rs_node_row(n: *mut VqeNode, gap: i16);
    fn qeaf_rs_node_text(n: *mut VqeNode, text: *const c_char);

    fn qeaf_rs_root(h: *const QeafHandle) -> *mut VqeNode;
    fn qeaf_rs_body(h: *const QeafHandle) -> *mut VqeNode;
    fn qeaf_rs_field(h: *const QeafHandle) -> *mut VqeNode;
    fn qeaf_rs_free(h: *mut QeafHandle);
    fn qeaf_rs_close(h: *mut QeafHandle);
    fn qeaf_rs_state(h: *mut QeafHandle, state: c_int);
    fn qeaf_rs_width(h: *mut QeafHandle, px: i32);
    fn qeaf_rs_height(h: *mut QeafHandle, px: i32);
    fn qeaf_rs_grow(h: *mut QeafHandle, grow: bool);
    fn qeaf_rs_slider_set(h: *mut QeafHandle, value: i32);
    fn qeaf_rs_switch_set(h: *mut QeafHandle, on: bool);
    fn qeaf_rs_checkbox_set(h: *mut QeafHandle, on: bool);
    fn qeaf_rs_progress_set(h: *mut QeafHandle, value: i32);
    fn qeaf_rs_dialog_action(h: *mut QeafHandle, label: *const c_char,
                             variant: c_int);
    fn qeaf_rs_menu_item(h: *mut QeafHandle, label: *const c_char, tone: c_int);
    fn qeaf_rs_on_tap(h: *mut QeafHandle, cb: Option<extern "C" fn(*mut c_void)>,
                      user: *mut c_void);
    fn qeaf_rs_tap(h: *mut QeafHandle);

    fn qeaf_rs_button(parent: *mut VqeNode, label: *const c_char,
                      variant: c_int, size: c_int) -> *mut QeafHandle;
    fn qeaf_rs_icon_button(parent: *mut VqeNode, glyph: *const c_char,
                           variant: c_int, size: c_int) -> *mut QeafHandle;
    fn qeaf_rs_card(parent: *mut VqeNode, title: *const c_char)
        -> *mut QeafHandle;
    fn qeaf_rs_panel(parent: *mut VqeNode, title: *const c_char)
        -> *mut QeafHandle;
    fn qeaf_rs_dialog(parent: *mut VqeNode, title: *const c_char,
                      message: *const c_char) -> *mut QeafHandle;
    fn qeaf_rs_bottom_sheet(parent: *mut VqeNode, title: *const c_char)
        -> *mut QeafHandle;
    fn qeaf_rs_navigation_bar(parent: *mut VqeNode, title: *const c_char,
                              back: *const c_char) -> *mut QeafHandle;
    fn qeaf_rs_status_bar(parent: *mut VqeNode, clock: *const c_char,
                          status: *const c_char) -> *mut QeafHandle;
    fn qeaf_rs_slider(parent: *mut VqeNode, label: *const c_char, min: i32,
                      max: i32, value: i32) -> *mut QeafHandle;
    fn qeaf_rs_switch(parent: *mut VqeNode, label: *const c_char, on: bool)
        -> *mut QeafHandle;
    fn qeaf_rs_checkbox(parent: *mut VqeNode, label: *const c_char, on: bool)
        -> *mut QeafHandle;
    fn qeaf_rs_progress(parent: *mut VqeNode, label: *const c_char, min: i32,
                        max: i32, value: i32, tone: c_int) -> *mut QeafHandle;
    fn qeaf_rs_notification(parent: *mut VqeNode, title: *const c_char,
                            detail: *const c_char, tone: c_int)
        -> *mut QeafHandle;
    fn qeaf_rs_widget(parent: *mut VqeNode, title: *const c_char,
                      metric: *const c_char, caption: *const c_char)
        -> *mut QeafHandle;
    fn qeaf_rs_app_icon(parent: *mut VqeNode, glyph: *const c_char,
                        label: *const c_char, tone: c_int, size: c_int)
        -> *mut QeafHandle;
    fn qeaf_rs_search_bar(parent: *mut VqeNode, placeholder: *const c_char)
        -> *mut QeafHandle;
    fn qeaf_rs_list_item(parent: *mut VqeNode, lead: *const c_char,
                         title: *const c_char, detail: *const c_char,
                         trail: *const c_char) -> *mut QeafHandle;
    fn qeaf_rs_context_menu(parent: *mut VqeNode, x: i32, y: i32)
        -> *mut QeafHandle;
}

pub const CANVAS: u32 = 0xF4F5F9;
pub const TEXT: u32 = 0x111827;
pub const MUTED: u32 = 0x5B6474;
pub const ACCENT: u32 = 0x4C6FFF;
pub const POSITIVE: u32 = 0x1F9D63;
pub const CAUTION: u32 = 0xB7791F;
pub const NEGATIVE: u32 = 0xC0392B;

#[derive(Clone, Copy, Debug)]
pub enum Size {
    Sm = 0,
    Md = 1,
    Lg = 2,
}

#[derive(Clone, Copy, Debug)]
pub enum Variant {
    Primary = 0,
    Secondary = 1,
    Ghost = 2,
    Danger = 3,
}

#[derive(Clone, Copy, Debug)]
pub enum State {
    Normal = 0,
    Active = 1,
    Focused = 2,
    Pressed = 3,
    Disabled = 4,
}

#[derive(Clone, Copy, Debug)]
pub enum Tone {
    Neutral = 0,
    Accent = 1,
    Positive = 2,
    Caution = 3,
    Negative = 4,
}

fn cstr(s: &str) -> CString {
    CString::new(s.replace('\0', "")).unwrap_or_default()
}

extern "C" fn rust_tap_trampoline(user: *mut c_void) {
    if user.is_null() {
        return;
    }
    let boxed = unsafe { &mut *(user as *mut TapBox) };
    (boxed.cb)();
}

/// Find a font folder at runtime. Order:
/// QEAF_FONT_DIR, ./engine/fonts, ../../engine/fonts, then the crate path.
fn find_font_dir() -> Option<std::path::PathBuf> {
    let mut candidates: Vec<std::path::PathBuf> = Vec::new();
    if let Ok(dir) = std::env::var("QEAF_FONT_DIR") {
        candidates.push(std::path::PathBuf::from(dir));
    }
    candidates.push(std::path::PathBuf::from("engine/fonts"));
    candidates.push(std::path::PathBuf::from("../../engine/fonts"));
    candidates.push(std::path::PathBuf::from(env!("CARGO_MANIFEST_DIR"))
        .join("../../engine/fonts"));

    candidates.into_iter().find(|dir| {
        dir.join("Montserrat-Medium.ttf").is_file()
    })
}

/// A borrowed node in a page tree.
#[derive(Clone, Copy)]
pub struct Node<'a> {
    ptr: *mut VqeNode,
    _marker: PhantomData<&'a Engine>,
}

impl Node<'_> {
    fn new(ptr: *mut VqeNode) -> Option<Self> {
        NonNull::new(ptr).map(|p| Node {
            ptr: p.as_ptr(),
            _marker: PhantomData,
        })
    }

    pub fn label(&self, text: &str, px: i32, rgb: u32) -> Option<Node<'_>> {
        let text = cstr(text);
        Node::new(unsafe { qeaf_rs_label(self.ptr, text.as_ptr(), px, rgb) })
    }

    pub fn is_valid(&self) -> bool {
        !self.ptr.is_null()
    }

    pub fn path(&self, svg: &str, vw: i32, vh: i32, rgb: u32) -> Option<Node<'_>> {
        let svg = cstr(svg);
        Node::new(unsafe {
            qeaf_rs_path(self.ptr, svg.as_ptr(), vw, vh, rgb)
        })
    }

    pub fn size(&self, w: i32, h: i32) {
        unsafe { qeaf_rs_node_size(self.ptr, w, h) }
    }

    pub fn pad(&self, px: i16) {
        unsafe { qeaf_rs_node_pad(self.ptr, px) }
    }

    pub fn background(&self, rgb: u32) {
        unsafe { qeaf_rs_node_bg(self.ptr, rgb) }
    }

    pub fn column(&self, gap: i16) {
        unsafe { qeaf_rs_node_column(self.ptr, gap) }
    }

    pub fn row(&self, gap: i16) {
        unsafe { qeaf_rs_node_row(self.ptr, gap) }
    }

    pub fn set_text(&self, text: &str) {
        let text = cstr(text);
        unsafe { qeaf_rs_node_text(self.ptr, text.as_ptr()) }
    }

    /// Plain container with no background.
    pub fn container(&self) -> Option<Node<'_>> {
        Node::new(unsafe { qeaf_rs_node(self.ptr) })
    }

    pub fn row_container(&self, gap: i16) -> Option<Node<'_>> {
        let n = self.container()?;
        n.row(gap);
        Some(n)
    }

    pub fn column_container(&self, gap: i16) -> Option<Node<'_>> {
        let n = self.container()?;
        n.column(gap);
        Some(n)
    }
}

/// Box kept on the Rust side for a tap callback.
struct TapBox {
    cb: Box<dyn FnMut()>,
}

/// One component. Dropping the handle frees its tap callback too.
pub struct Component<'a> {
    handle: *mut QeafHandle,
    tap_cb: *mut TapBox,
    _marker: PhantomData<&'a Engine>,
}

impl<'a> Component<'a> {
    fn wrap(handle: *mut QeafHandle) -> Option<Self> {
        NonNull::new(handle).map(|_| Component {
            handle,
            tap_cb: std::ptr::null_mut(),
            _marker: PhantomData,
        })
    }

    pub fn node(&self) -> Node<'a> {
        let ptr = unsafe { qeaf_rs_root(self.handle) };
        Node::new(ptr).expect("component root")
    }

    pub fn body(&self) -> Option<Node<'a>> {
        Node::new(unsafe { qeaf_rs_body(self.handle) })
    }

    pub fn field(&self) -> Option<Node<'a>> {
        Node::new(unsafe { qeaf_rs_field(self.handle) })
    }

    pub fn set_state(&mut self, state: State) {
        unsafe { qeaf_rs_state(self.handle, state as c_int) }
    }

    pub fn width(&mut self, px: i32) {
        unsafe { qeaf_rs_width(self.handle, px) }
    }

    pub fn height(&mut self, px: i32) {
        unsafe { qeaf_rs_height(self.handle, px) }
    }

    pub fn grow(&mut self, grow: bool) {
        unsafe { qeaf_rs_grow(self.handle, grow) }
    }

    pub fn close(&mut self) {
        unsafe { qeaf_rs_close(self.handle) }
    }

    pub fn slider_set(&mut self, value: i32) {
        unsafe { qeaf_rs_slider_set(self.handle, value) }
    }

    pub fn switch_set(&mut self, on: bool) {
        unsafe { qeaf_rs_switch_set(self.handle, on) }
    }

    pub fn checkbox_set(&mut self, on: bool) {
        unsafe { qeaf_rs_checkbox_set(self.handle, on) }
    }

    pub fn progress_set(&mut self, value: i32) {
        unsafe { qeaf_rs_progress_set(self.handle, value) }
    }

    pub fn dialog_action(&mut self, label: &str, variant: Variant) {
        let label = cstr(label);
        unsafe {
            qeaf_rs_dialog_action(self.handle, label.as_ptr(), variant as c_int)
        }
    }

    pub fn menu_item(&mut self, label: &str, tone: Tone) {
        let label = cstr(label);
        unsafe { qeaf_rs_menu_item(self.handle, label.as_ptr(), tone as c_int) }
    }

    /// Register a tap callback. The callback must live for the page lifetime.
    pub fn on_tap<F>(&mut self, cb: F)
    where
        F: FnMut() + 'static,
    {
        if !self.tap_cb.is_null() {
            unsafe { drop(Box::from_raw(self.tap_cb)) };
            self.tap_cb = std::ptr::null_mut();
        }
        let boxed = Box::new(TapBox { cb: Box::new(cb) });
        let ptr = Box::into_raw(boxed);
        self.tap_cb = ptr;
        unsafe {
            qeaf_rs_on_tap(self.handle, Some(rust_tap_trampoline),
                           ptr as *mut c_void)
        }
    }

    /// Test helper: fire the tap callback attached to this component.
    pub fn tap(&self) {
        unsafe { qeaf_rs_tap(self.handle) }
    }
}

impl Drop for Component<'_> {
    fn drop(&mut self) {
        if !self.tap_cb.is_null() {
            unsafe { drop(Box::from_raw(self.tap_cb)) };
        }
        unsafe { qeaf_rs_free(self.handle) }
    }
}

/// Display, framebuffer and page.
pub struct Engine {
    disp: *mut VqeDisplay,
    page: *mut VqeNode,
    fb: Box<[u32]>,
    w: i32,
    h: i32,
}

impl Engine {
    pub fn new(w: i32, h: i32) -> Engine {
        assert!(w > 0 && h > 0, "display must be positive");
        unsafe { qeaf_rs_theme(false) };
        if let Some(dir) = find_font_dir() {
            let dir = cstr(&dir.to_string_lossy());
            unsafe { qeaf_rs_font_dir(dir.as_ptr()) };
        }
        let fb = vec![0u32; (w * h) as usize].into_boxed_slice();
        let page = unsafe { qeaf_rs_page(w, h) };
        assert!(!page.is_null(), "page allocation failed");
        let disp = unsafe { vqe_display_create(w, h, fb.as_ptr() as *mut u32) };
        assert!(!disp.is_null(), "display allocation failed");
        unsafe { vqe_display_set_root(disp, page) };
        Engine { disp, page, fb, w, h }
    }

    pub fn page(&self) -> Node<'_> {
        Node {
            ptr: self.page,
            _marker: PhantomData,
        }
    }

    pub fn theme(&self, dark: bool) {
        unsafe { qeaf_rs_theme(dark) }
    }

    /// Point the wrapper at a folder that holds Montserrat-Medium.ttf.
    pub fn font_dir(&self, dir: &str) {
        let dir = cstr(dir);
        unsafe { qeaf_rs_font_dir(dir.as_ptr()) }
    }

    pub fn animations(&self, on: bool) {
        unsafe { qeaf_rs_animations(on) }
    }

    pub fn layout(&self) {
        unsafe { vqe_layout(self.page, self.w, self.h) }
    }

    pub fn refresh(&self) {
        unsafe { vqe_display_refresh(self.disp) }
    }

    pub fn tick(&self, ms: u32) {
        unsafe { vqe_tick(ms) }
    }

    pub fn size(&self) -> (i32, i32) {
        (self.w, self.h)
    }

    pub fn frame(&self) -> &[u32] {
        &self.fb
    }

    pub fn pixel(&self, x: i32, y: i32) -> Option<u32> {
        if x < 0 || y < 0 || x >= self.w || y >= self.h {
            return None;
        }
        Some(self.fb[(y * self.w + x) as usize])
    }

    pub fn save_ppm(&self, path: impl AsRef<Path>) -> std::io::Result<()> {
        use std::io::Write;
        let mut out = std::io::BufWriter::new(std::fs::File::create(path)?);
        write!(out, "P6\n{} {}\n255\n", self.w, self.h)?;
        let mut rgb = Vec::with_capacity((self.w * self.h * 3) as usize);
        for px in self.fb.iter() {
            rgb.push((px >> 16) as u8);
            rgb.push((px >> 8) as u8);
            rgb.push(*px as u8);
        }
        out.write_all(&rgb)
    }

    fn parent(&self) -> *mut VqeNode {
        self.page
    }

    pub fn label(&self, text: &str, px: i32, rgb: u32) -> Option<Node<'_>> {
        let text = cstr(text);
        Node::new(unsafe {
            qeaf_rs_label(self.parent(), text.as_ptr(), px, rgb)
        })
    }

    pub fn button(&self, label: &str, variant: Variant, size: Size) -> Component<'_> {
        let label = cstr(label);
        Component::wrap(unsafe {
            qeaf_rs_button(self.parent(), label.as_ptr(), variant as c_int,
                           size as c_int)
        })
        .expect("button")
    }

    pub fn icon_button(&self, glyph: &str, variant: Variant,
                       size: Size) -> Component<'_> {
        let glyph = cstr(glyph);
        Component::wrap(unsafe {
            qeaf_rs_icon_button(self.parent(), glyph.as_ptr(),
                                variant as c_int, size as c_int)
        })
        .expect("icon button")
    }

    pub fn card(&self, title: &str) -> Component<'_> {
        let title = cstr(title);
        Component::wrap(unsafe { qeaf_rs_card(self.parent(), title.as_ptr()) })
            .expect("card")
    }

    pub fn panel(&self, title: &str) -> Component<'_> {
        let title = cstr(title);
        Component::wrap(unsafe { qeaf_rs_panel(self.parent(), title.as_ptr()) })
            .expect("panel")
    }

    pub fn dialog(&self, title: &str, message: &str) -> Component<'_> {
        let title = cstr(title);
        let message = cstr(message);
        Component::wrap(unsafe {
            qeaf_rs_dialog(self.parent(), title.as_ptr(), message.as_ptr())
        })
        .expect("dialog")
    }

    pub fn bottom_sheet(&self, title: &str) -> Component<'_> {
        let title = cstr(title);
        Component::wrap(unsafe {
            qeaf_rs_bottom_sheet(self.parent(), title.as_ptr())
        })
        .expect("sheet")
    }

    pub fn navigation_bar(&self, title: &str, back: &str) -> Component<'_> {
        let title = cstr(title);
        let back = cstr(back);
        Component::wrap(unsafe {
            qeaf_rs_navigation_bar(self.parent(), title.as_ptr(), back.as_ptr())
        })
        .expect("navigation bar")
    }

    pub fn status_bar(&self, clock: &str, status: &str) -> Component<'_> {
        let clock = cstr(clock);
        let status = cstr(status);
        Component::wrap(unsafe {
            qeaf_rs_status_bar(self.parent(), clock.as_ptr(), status.as_ptr())
        })
        .expect("status bar")
    }

    pub fn slider(&self, label: &str, min: i32, max: i32,
                  value: i32) -> Component<'_> {
        let label = cstr(label);
        Component::wrap(unsafe {
            qeaf_rs_slider(self.parent(), label.as_ptr(), min, max, value)
        })
        .expect("slider")
    }

    pub fn switch(&self, label: &str, on: bool) -> Component<'_> {
        let label = cstr(label);
        Component::wrap(unsafe {
            qeaf_rs_switch(self.parent(), label.as_ptr(), on)
        })
        .expect("switch")
    }

    pub fn checkbox(&self, label: &str, on: bool) -> Component<'_> {
        let label = cstr(label);
        Component::wrap(unsafe {
            qeaf_rs_checkbox(self.parent(), label.as_ptr(), on)
        })
        .expect("checkbox")
    }

    pub fn progress(&self, label: &str, min: i32, max: i32, value: i32,
                    tone: Tone) -> Component<'_> {
        let label = cstr(label);
        Component::wrap(unsafe {
            qeaf_rs_progress(self.parent(), label.as_ptr(), min, max, value,
                             tone as c_int)
        })
        .expect("progress")
    }

    pub fn notification(&self, title: &str, detail: &str,
                        tone: Tone) -> Component<'_> {
        let title = cstr(title);
        let detail = cstr(detail);
        Component::wrap(unsafe {
            qeaf_rs_notification(self.parent(), title.as_ptr(), detail.as_ptr(),
                                 tone as c_int)
        })
        .expect("notification")
    }

    pub fn widget(&self, title: &str, metric: &str,
                  caption: &str) -> Component<'_> {
        let title = cstr(title);
        let metric = cstr(metric);
        let caption = cstr(caption);
        Component::wrap(unsafe {
            qeaf_rs_widget(self.parent(), title.as_ptr(), metric.as_ptr(),
                           caption.as_ptr())
        })
        .expect("widget")
    }

    pub fn app_icon(&self, glyph: &str, label: &str, tone: Tone,
                    size: Size) -> Component<'_> {
        let glyph = cstr(glyph);
        let label = cstr(label);
        Component::wrap(unsafe {
            qeaf_rs_app_icon(self.parent(), glyph.as_ptr(), label.as_ptr(),
                             tone as c_int, size as c_int)
        })
        .expect("app icon")
    }

    pub fn search_bar(&self, placeholder: &str) -> Component<'_> {
        let placeholder = cstr(placeholder);
        Component::wrap(unsafe {
            qeaf_rs_search_bar(self.parent(), placeholder.as_ptr())
        })
        .expect("search bar")
    }

    pub fn list_item(&self, lead: &str, title: &str, detail: &str,
                     trail: &str) -> Component<'_> {
        let lead = cstr(lead);
        let title = cstr(title);
        let detail = cstr(detail);
        let trail = cstr(trail);
        Component::wrap(unsafe {
            qeaf_rs_list_item(self.parent(), lead.as_ptr(), title.as_ptr(),
                              detail.as_ptr(), trail.as_ptr())
        })
        .expect("list item")
    }

    pub fn context_menu(&self, x: i32, y: i32) -> Component<'_> {
        Component::wrap(unsafe { qeaf_rs_context_menu(self.parent(), x, y) })
            .expect("context menu")
    }
}

impl Drop for Engine {
    fn drop(&mut self) {
        unsafe {
            vqe_display_set_root(self.disp, std::ptr::null_mut());
            vqe_node_delete(self.page);
            vqe_display_free(self.disp);
        }
    }
}
