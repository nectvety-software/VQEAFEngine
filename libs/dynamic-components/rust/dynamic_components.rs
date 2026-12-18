//! `dynamic_components` - Rust port of DynamicComponents-AI2.
//!
//! Original: <https://github.com/ysfchn/DynamicComponents-AI2> (MIT), a Java
//! extension for MIT App Inventor 2 that creates Android components at
//! runtime by reflection and exposes a registry of IDs, property
//! get/set/invoke by name, component metadata, ordering, and bulk creation
//! from JSON schema templates.
//!
//! This port keeps that object model on a `no_std`, allocation-free widget
//! tree:
//!
//! - components are plain data (kind + property overrides) in fixed slots;
//! - IDs are fixed-size strings, `create`/`remove`/`change_id`/`replace_id`;
//! - properties, functions and events come from static metadata tables
//!   (Rust has no runtime reflection) and are addressed by name;
//! - parents are arrangement components (`Row`/`Column`), and ordering is the
//!   slot order among siblings;
//! - `schema()` expands the same JSON template format the original accepts
//!   (`metadata-version: 1`, `keys`, `components` with `{key}` substitution).
//!
//! Rendering is delegated: the app implements [`Renderer`] (QEAF canvas,
//! VQGraphies, a test recorder, ...). Layout is computed by [`layout`].
//!
//! What does not map: Android views, Java reflection, Yail types and the
//! UI-thread handler. They are replaced by slots, static tables, [`Value`]
//! and a polled [`Event`] queue.

#![allow(dead_code)]

pub const MAX_COMPONENTS: usize = 32;
pub const MAX_ID: usize = 32;
pub const MAX_TEXT: usize = 64;
pub const MAX_NAME: usize = 24;
pub const MAX_OVERRIDES: usize = 8;
pub const MAX_EVENTS: usize = 16;
pub const MAX_SCHEMA_PARAMS: usize = 16;
pub const MAX_SCHEMA_DEPTH: usize = 8;

pub const VERSION: u32 = 11;
pub const VERSION_NAME: &str = "2.3.1-port";

// ---------------------------------------------------------------- errors

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Error {
    InvalidComponent,
    DuplicateId,
    MissingId,
    IdTaken,
    InvalidParent,
    InvalidProperty,
    InvalidValue,
    NoSpace,
    Overflow,
    SchemaVersion,
    SchemaParamCount,
    SchemaEmpty,
    Json,
}

// ------------------------------------------------------------------ text

/// Fixed-capacity UTF-8 string.
#[derive(Clone, Copy)]
pub struct Text {
    bytes: [u8; MAX_TEXT],
    len: u8,
}

impl Text {
    pub const fn new() -> Self {
        Self { bytes: [0; MAX_TEXT], len: 0 }
    }

    /// Truncates to what fits (long values never panic in a native module).
    pub fn from(value: &str) -> Self {
        let mut text = Self::new();
        let max = if value.len() > MAX_TEXT - 1 { MAX_TEXT - 1 } else { value.len() };
        text.bytes[..max].copy_from_slice(&value.as_bytes()[..max]);
        text.len = max as u8;
        text
    }

    pub fn as_str(&self) -> &str {
        core::str::from_utf8(&self.bytes[..self.len as usize]).unwrap_or("")
    }

    pub fn eq_ignore_ascii_case(&self, other: &str) -> bool {
        self.as_str().eq_ignore_ascii_case(other)
    }
}

impl Default for Text {
    fn default() -> Self {
        Self::new()
    }
}

impl PartialEq for Text {
    fn eq(&self, other: &Self) -> bool {
        self.as_str() == other.as_str()
    }
}
impl Eq for Text {}

/// Fixed-capacity component id.
#[derive(Clone, Copy)]
pub struct Id {
    bytes: [u8; MAX_ID],
    len: u8,
}

impl Id {
    pub const fn new() -> Self {
        Self { bytes: [0; MAX_ID], len: 0 }
    }

    pub fn from(value: &str) -> Self {
        let mut id = Self::new();
        let max = if value.len() > MAX_ID - 1 { MAX_ID - 1 } else { value.len() };
        id.bytes[..max].copy_from_slice(&value.as_bytes()[..max]);
        id.len = max as u8;
        id
    }

    pub fn as_str(&self) -> &str {
        core::str::from_utf8(&self.bytes[..self.len as usize]).unwrap_or("")
    }

    pub fn is_empty(&self) -> bool {
        self.len == 0
    }

    pub fn matches(&self, other: &str) -> bool {
        self.as_str() == other
    }
}

impl Default for Id {
    fn default() -> Self {
        Self::new()
    }
}

impl PartialEq for Id {
    fn eq(&self, other: &Self) -> bool {
        self.as_str() == other.as_str()
    }
}
impl Eq for Id {}

// ------------------------------------------------------------------ rect

#[derive(Clone, Copy, PartialEq, Eq, Default, Debug)]
pub struct Rect {
    pub x: i32,
    pub y: i32,
    pub w: i32,
    pub h: i32,
}

impl Rect {
    pub fn contains(&self, x: i32, y: i32) -> bool {
        x >= self.x && x < self.x + self.w && y >= self.y && y < self.y + self.h
    }
}

// ----------------------------------------------------------------- value

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum ValueKind {
    Text,
    Colour,
    Int,
    Bool,
}

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Value {
    Text(Text),
    Colour(u16),
    Int(i32),
    Bool(bool),
}

impl Value {
    pub fn kind(&self) -> ValueKind {
        match self {
            Value::Text(_) => ValueKind::Text,
            Value::Colour(_) => ValueKind::Colour,
            Value::Int(_) => ValueKind::Int,
            Value::Bool(_) => ValueKind::Bool,
        }
    }

    pub fn as_int(&self) -> i32 {
        match self {
            Value::Int(v) => *v,
            Value::Bool(v) => *v as i32,
            Value::Colour(v) => *v as i32,
            Value::Text(t) => {
                let mut value = 0i32;
                let mut negative = false;
                for (i, c) in t.as_str().bytes().enumerate() {
                    if i == 0 && c == b'-' {
                        negative = true;
                    } else if c.is_ascii_digit() {
                        value = value.wrapping_mul(10).wrapping_add((c - b'0') as i32);
                    }
                }
                if negative { -value } else { value }
            }
        }
    }

    pub fn as_bool(&self) -> bool {
        match self {
            Value::Bool(v) => *v,
            Value::Int(v) => *v != 0,
            Value::Colour(v) => *v != 0,
            Value::Text(t) => t.eq_ignore_ascii_case("true") || t.as_str() == "1",
        }
    }

    pub fn as_text(&self) -> Text {
        match self {
            Value::Text(t) => *t,
            Value::Bool(v) => Text::from(if *v { "true" } else { "false" }),
            Value::Int(v) => {
                let mut buffer = [0u8; 12];
                let mut n = *v;
                let negative = n < 0;
                if negative { n = -n; }
                let mut count = 0;
                if n == 0 { buffer[0] = b'0'; count = 1; }
                while n > 0 {
                    buffer[count] = b'0' + (n % 10) as u8;
                    n /= 10;
                    count += 1;
                }
                let mut out = Text::new();
                let mut bytes = [0u8; MAX_TEXT];
                let mut pos = 0;
                if negative { bytes[pos] = b'-'; pos += 1; }
                while count > 0 {
                    count -= 1;
                    bytes[pos] = buffer[count];
                    pos += 1;
                }
                out = Text::from(core::str::from_utf8(&bytes[..pos]).unwrap_or(""));
                out
            }
            Value::Colour(v) => {
                let mut bytes = [0u8; 7];
                bytes[0] = b'#';
                const HEX: &[u8; 16] = b"0123456789abcdef";
                let r = ((v >> 11) & 0x1F) as u32 * 255 / 31;
                let g = ((v >> 5) & 0x3F) as u32 * 255 / 63;
                let b = (v & 0x1F) as u32 * 255 / 31;
                for (i, c) in [r, g, b].iter().enumerate() {
                    bytes[1 + i * 2] = HEX[(c / 16) as usize];
                    bytes[2 + i * 2] = HEX[(c % 16) as usize];
                }
                Text::from(core::str::from_utf8(&bytes).unwrap_or(""))
            }
        }
    }

    /// Parses `text` into the requested kind. Colours accept `#RRGGBB`,
    /// `#RGB` and decimal RGB565; ints and bools accept their usual text.
    pub fn parse(kind: ValueKind, text: &str) -> Result<Value, Error> {
        match kind {
            ValueKind::Text => Ok(Value::Text(Text::from(text))),
            ValueKind::Bool => {
                if text.eq_ignore_ascii_case("true") || text == "1" {
                    Ok(Value::Bool(true))
                } else if text.eq_ignore_ascii_case("false") || text == "0" {
                    Ok(Value::Bool(false))
                } else {
                    Err(Error::InvalidValue)
                }
            }
            ValueKind::Int => {
                let mut value = 0i32;
                let mut negative = false;
                for (i, c) in text.bytes().enumerate() {
                    if i == 0 && c == b'-' {
                        negative = true;
                    } else if c.is_ascii_digit() {
                        value = value.wrapping_mul(10).wrapping_add((c - b'0') as i32);
                    } else {
                        return Err(Error::InvalidValue);
                    }
                }
                Ok(Value::Int(if negative { -value } else { value }))
            }
            ValueKind::Colour => parse_colour(text),
        }
    }
}

/// `#RRGGBB`, `#RGB` or a decimal RGB565 number.
pub fn parse_colour(text: &str) -> Result<Value, Error> {
    let text = text.trim();
    if let Some(hex) = text.strip_prefix('#') {
        if hex.len() == 6 || hex.len() == 3 {
            let mut r = 0u32;
            let mut g = 0u32;
            let mut b = 0u32;
            let expand = |value: u32| value * 255 / ((1 << 4) - 1);
            if hex.len() == 6 {
                r = u32::from_str_radix(&hex[0..2], 16).map_err(|_| Error::InvalidValue)?;
                g = u32::from_str_radix(&hex[2..4], 16).map_err(|_| Error::InvalidValue)?;
                b = u32::from_str_radix(&hex[4..6], 16).map_err(|_| Error::InvalidValue)?;
            } else {
                r = expand(u32::from_str_radix(&hex[0..1], 16).map_err(|_| Error::InvalidValue)?);
                g = expand(u32::from_str_radix(&hex[1..2], 16).map_err(|_| Error::InvalidValue)?);
                b = expand(u32::from_str_radix(&hex[2..3], 16).map_err(|_| Error::InvalidValue)?);
            }
            return Ok(Value::Colour(((r as u16 * 31 / 255) << 11)
                                    | ((g as u16 * 63 / 255) << 5)
                                    | (b as u16 * 31 / 255)));
        }
        return Err(Error::InvalidValue);
    }
    let mut value = 0u32;
    if text.is_empty() {
        return Err(Error::InvalidValue);
    }
    for c in text.bytes() {
        if !c.is_ascii_digit() {
            return Err(Error::InvalidValue);
        }
        value = value * 10 + (c - b'0') as u32;
    }
    if value > 65535 {
        return Err(Error::InvalidValue);
    }
    Ok(Value::Colour(value as u16))
}

// -------------------------------------------------------------- metadata

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Kind {
    Button,
    Label,
    Card,
    Checkbox,
    Slider,
    TextBox,
    Row,
    Column,
}

pub const KINDS: [Kind; 8] = [
    Kind::Button, Kind::Label, Kind::Card, Kind::Checkbox,
    Kind::Slider, Kind::TextBox, Kind::Row, Kind::Column,
];

pub struct PropertyMeta {
    pub name: &'static str,
    pub kind: ValueKind,
    pub default: Value,
    pub designer_only: bool,
    pub description: &'static str,
}

pub struct FunctionMeta {
    pub name: &'static str,
    pub description: &'static str,
}

pub struct EventMeta {
    pub name: &'static str,
    pub description: &'static str,
}

pub struct ComponentMeta {
    pub type_name: &'static str,
    pub description: &'static str,
    pub version: u32,
    pub non_visible: bool,
    pub properties: &'static [PropertyMeta],
    pub functions: &'static [FunctionMeta],
    pub events: &'static [EventMeta],
}

const fn prop(name: &'static str, kind: ValueKind, default: Value, description: &'static str) -> PropertyMeta {
    PropertyMeta { name, kind, default, designer_only: false, description }
}

const TEXT_COLOUR_DEFAULT: Value = Value::Colour(0x2104); // #1b1b1f-ish

static BUTTON_PROPS: [PropertyMeta; 7] = [
    prop("Text", ValueKind::Text, Value::Text(Text::new()), "Button caption"),
    prop("TextColor", ValueKind::Colour, TEXT_COLOUR_DEFAULT, "Caption colour"),
    prop("BackgroundColor", ValueKind::Colour, Value::Colour(0x0590), "Fill colour"),
    prop("FontSize", ValueKind::Int, Value::Int(24), "Text size in px"),
    prop("CornerRadius", ValueKind::Int, Value::Int(999), "Corner radius"),
    prop("Visible", ValueKind::Bool, Value::Bool(true), "Whether it is drawn"),
    prop("Enabled", ValueKind::Bool, Value::Bool(true), "Whether it accepts input"),
];

static LABEL_PROPS: [PropertyMeta; 5] = [
    prop("Text", ValueKind::Text, Value::Text(Text::new()), "Label caption"),
    prop("TextColor", ValueKind::Colour, TEXT_COLOUR_DEFAULT, "Text colour"),
    prop("BackgroundColor", ValueKind::Colour, Value::Colour(0xFFFF), "Background colour"),
    prop("FontSize", ValueKind::Int, Value::Int(24), "Text size in px"),
    prop("Visible", ValueKind::Bool, Value::Bool(true), "Whether it is drawn"),
];

static CARD_PROPS: [PropertyMeta; 4] = [
    prop("BackgroundColor", ValueKind::Colour, Value::Colour(0xFFFF), "Fill colour"),
    prop("CornerRadius", ValueKind::Int, Value::Int(16), "Corner radius"),
    prop("Visible", ValueKind::Bool, Value::Bool(true), "Whether it is drawn"),
    prop("Elevation", ValueKind::Int, Value::Int(1), "Shadow level 0..3"),
];

static CHECKBOX_PROPS: [PropertyMeta; 5] = [
    prop("Text", ValueKind::Text, Value::Text(Text::new()), "Checkbox caption"),
    prop("Checked", ValueKind::Bool, Value::Bool(false), "Checked state"),
    prop("TextColor", ValueKind::Colour, TEXT_COLOUR_DEFAULT, "Text colour"),
    prop("BackgroundColor", ValueKind::Colour, Value::Colour(0xFFFF), "Box colour"),
    prop("Visible", ValueKind::Bool, Value::Bool(true), "Whether it is drawn"),
];

static SLIDER_PROPS: [PropertyMeta; 5] = [
    prop("Value", ValueKind::Int, Value::Int(0), "Current value"),
    prop("MinValue", ValueKind::Int, Value::Int(0), "Minimum"),
    prop("MaxValue", ValueKind::Int, Value::Int(100), "Maximum"),
    prop("BackgroundColor", ValueKind::Colour, Value::Colour(0xdedb), "Track colour"),
    prop("Visible", ValueKind::Bool, Value::Bool(true), "Whether it is drawn"),
];

static TEXTBOX_PROPS: [PropertyMeta; 6] = [
    prop("Text", ValueKind::Text, Value::Text(Text::new()), "Contents"),
    prop("Hint", ValueKind::Text, Value::Text(Text::new()), "Placeholder"),
    prop("TextColor", ValueKind::Colour, TEXT_COLOUR_DEFAULT, "Text colour"),
    prop("BackgroundColor", ValueKind::Colour, Value::Colour(0xFFFF), "Field colour"),
    prop("CornerRadius", ValueKind::Int, Value::Int(8), "Corner radius"),
    prop("Visible", ValueKind::Bool, Value::Bool(true), "Whether it is drawn"),
];

static ARRANGEMENT_PROPS: [PropertyMeta; 2] = [
    prop("Visible", ValueKind::Bool, Value::Bool(true), "Whether children are drawn"),
    prop("Gap", ValueKind::Int, Value::Int(8), "Space between children"),
];

static BUTTON_FUNCS: [FunctionMeta; 1] = [
    FunctionMeta { name: "PerformClick", description: "Fires the Clicked event" },
];
static CHECKBOX_FUNCS: [FunctionMeta; 1] = [
    FunctionMeta { name: "Toggle", description: "Flips Checked" },
];
static SLIDER_FUNCS: [FunctionMeta; 1] = [
    FunctionMeta { name: "SetValue", description: "Sets Value (one int argument)" },
];
static TEXTBOX_FUNCS: [FunctionMeta; 1] = [
    FunctionMeta { name: "Clear", description: "Empties Text" },
];
static NO_FUNCS: [FunctionMeta; 0] = [];

static BUTTON_EVENTS: [EventMeta; 1] = [
    EventMeta { name: "Clicked", description: "Button was clicked" },
];
static CHECKBOX_EVENTS: [EventMeta; 1] = [
    EventMeta { name: "Changed", description: "Checked changed" },
];
static SLIDER_EVENTS: [EventMeta; 1] = [
    EventMeta { name: "PositionChanged", description: "Value changed" },
];
static TEXTBOX_EVENTS: [EventMeta; 1] = [
    EventMeta { name: "TextChanged", description: "Text changed" },
];
static NO_EVENTS: [EventMeta; 0] = [];

impl Kind {
    pub fn type_name(self) -> &'static str {
        match self {
            Kind::Button => "Button",
            Kind::Label => "Label",
            Kind::Card => "Card",
            Kind::Checkbox => "Checkbox",
            Kind::Slider => "Slider",
            Kind::TextBox => "TextBox",
            Kind::Row => "Row",
            Kind::Column => "Column",
        }
    }

    pub fn from_name(name: &str) -> Option<Kind> {
        for kind in KINDS {
            if name.eq_ignore_ascii_case(kind.type_name()) {
                return Some(kind);
            }
        }
        None
    }

    pub fn is_arrangement(self) -> bool {
        matches!(self, Kind::Row | Kind::Column)
    }

    pub fn meta(self) -> &'static ComponentMeta {
        match self {
            Kind::Button => &BUTTON_META,
            Kind::Label => &LABEL_META,
            Kind::Card => &CARD_META,
            Kind::Checkbox => &CHECKBOX_META,
            Kind::Slider => &SLIDER_META,
            Kind::TextBox => &TEXTBOX_META,
            Kind::Row => &ROW_META,
            Kind::Column => &COLUMN_META,
        }
    }

    pub fn preferred_height(self) -> i32 {
        match self {
            Kind::Button => 72,
            Kind::Label => 40,
            Kind::Card => 96,
            Kind::Checkbox => 56,
            Kind::Slider => 56,
            Kind::TextBox => 64,
            Kind::Row | Kind::Column => 0,
        }
    }
}

static BUTTON_META: ComponentMeta = ComponentMeta {
    type_name: "Button", description: "A tappable Material button",
    version: 1, non_visible: false,
    properties: &BUTTON_PROPS, functions: &BUTTON_FUNCS, events: &BUTTON_EVENTS,
};
static LABEL_META: ComponentMeta = ComponentMeta {
    type_name: "Label", description: "A text label",
    version: 1, non_visible: false,
    properties: &LABEL_PROPS, functions: &NO_FUNCS, events: &NO_EVENTS,
};
static CARD_META: ComponentMeta = ComponentMeta {
    type_name: "Card", description: "A rounded surface that groups children",
    version: 1, non_visible: false,
    properties: &CARD_PROPS, functions: &NO_FUNCS, events: &NO_EVENTS,
};
static CHECKBOX_META: ComponentMeta = ComponentMeta {
    type_name: "Checkbox", description: "A boolean checkbox with a caption",
    version: 1, non_visible: false,
    properties: &CHECKBOX_PROPS, functions: &CHECKBOX_FUNCS, events: &CHECKBOX_EVENTS,
};
static SLIDER_META: ComponentMeta = ComponentMeta {
    type_name: "Slider", description: "An integer slider",
    version: 1, non_visible: false,
    properties: &SLIDER_PROPS, functions: &SLIDER_FUNCS, events: &SLIDER_EVENTS,
};
static TEXTBOX_META: ComponentMeta = ComponentMeta {
    type_name: "TextBox", description: "A single-line text field",
    version: 1, non_visible: false,
    properties: &TEXTBOX_PROPS, functions: &TEXTBOX_FUNCS, events: &TEXTBOX_EVENTS,
};
static ROW_META: ComponentMeta = ComponentMeta {
    type_name: "Row", description: "Horizontal arrangement",
    version: 1, non_visible: false,
    properties: &ARRANGEMENT_PROPS, functions: &NO_FUNCS, events: &NO_EVENTS,
};
static COLUMN_META: ComponentMeta = ComponentMeta {
    type_name: "Column", description: "Vertical arrangement",
    version: 1, non_visible: false,
    properties: &ARRANGEMENT_PROPS, functions: &NO_FUNCS, events: &NO_EVENTS,
};

// ---------------------------------------------------------------- widget

#[derive(Clone, Copy)]
pub struct PropertyOverride {
    pub name: Text,
    pub value: Value,
}

#[derive(Clone, Copy)]
pub struct Widget {
    pub kind: Kind,
    pub id: Id,
    pub parent: Id,
    pub rect: Rect,
    overrides: [PropertyOverride; MAX_OVERRIDES],
    override_count: u8,
}

impl Widget {
    fn new(kind: Kind, id: Id, parent: Id) -> Self {
        Self {
            kind,
            id,
            parent,
            rect: Rect::default(),
            overrides: [PropertyOverride { name: Text::new(), value: Value::Int(0) };
                        MAX_OVERRIDES],
            override_count: 0,
        }
    }

    pub fn override_count(&self) -> usize {
        self.override_count as usize
    }

    fn find_override(&self, name: &str) -> Option<usize> {
        for i in 0..self.override_count as usize {
            if self.overrides[i].name.eq_ignore_ascii_case(name) {
                return Some(i);
            }
        }
        None
    }

    pub fn get(&self, name: &str) -> Option<Value> {
        if let Some(index) = self.find_override(name) {
            return Some(self.overrides[index].value);
        }
        for meta in self.kind.meta().properties {
            if meta.name.eq_ignore_ascii_case(name) {
                return Some(meta.default);
            }
        }
        None
    }

    pub fn set(&mut self, name: &str, value: Value) -> Result<(), Error> {
        let meta = self.kind.meta().properties.iter()
            .find(|m| m.name.eq_ignore_ascii_case(name))
            .ok_or(Error::InvalidProperty)?;
        // Coerce like the AI2 invoke argument conversion (string -> typed).
        let value = coerce_value(meta.kind, value)?;
        if let Some(index) = self.find_override(name) {
            self.overrides[index].value = value;
            return Ok(());
        }
        if (self.override_count as usize) < MAX_OVERRIDES {
            let index = self.override_count as usize;
            self.overrides[index] = PropertyOverride { name: Text::from(name), value };
            self.override_count += 1;
            return Ok(());
        }
        Err(Error::NoSpace)
    }
}

fn coerce_value(kind: ValueKind, value: Value) -> Result<Value, Error> {
    let coerced = match kind {
        ValueKind::Text => Value::Text(value.as_text()),
        ValueKind::Int => Value::Int(value.as_int()),
        ValueKind::Bool => Value::Bool(value.as_bool()),
        ValueKind::Colour => match value {
            Value::Colour(_) => value,
            Value::Int(v) => Value::Colour(v as u16),
            Value::Text(t) => parse_colour(t.as_str())?,
            Value::Bool(v) => Value::Colour(v as u16),
        },
    };
    if coerced.kind() == kind { Ok(coerced) } else { Err(Error::InvalidValue) }
}

// ---------------------------------------------------------------- events

#[derive(Clone, Copy)]
pub enum Event {
    ComponentBuilt { id: Id, kind: Kind },
    SchemaCreated { name: Text, parameter_count: u8 },
    WidgetEvent { id: Id, name: Text },
    PropertyChanged { id: Id, name: Text },
}

// -------------------------------------------------------------- renderer

/// Drawing adapter supplied by the app (QEAF canvas, VQGraphies, test mock).
pub trait Renderer {
    fn rect(&mut self, rect: Rect, radius: i32, colour: u16);
    fn text(&mut self, x: i32, y: i32, text: &str, size: u32, bold: bool, fg: u16, bg: u16);
    fn text_width(&mut self, text: &str, size: u32) -> i32;
}

// -------------------------------------------------------------- registry

pub struct DynamicComponents {
    slots: [Option<Widget>; MAX_COMPONENTS],
    last_used_id: Id,
    id_counter: u32,
    events: [Option<Event>; MAX_EVENTS],
    event_head: usize,
    event_tail: usize,
    screen: Rect,
    ephemeral: Option<Widget>,
}

impl DynamicComponents {
    pub fn new() -> Self {
        Self {
            slots: [None; MAX_COMPONENTS],
            last_used_id: Id::new(),
            id_counter: 0,
            events: [None; MAX_EVENTS],
            event_head: 0,
            event_tail: 0,
            screen: Rect { x: 0, y: 0, w: 720, h: 1560 },
            ephemeral: None,
        }
    }

    pub fn version(&self) -> u32 { VERSION }
    pub fn version_name(&self) -> &'static str { VERSION_NAME }

    /// Root arrangement rectangle used by [`layout`].
    pub fn set_screen(&mut self, rect: Rect) { self.screen = rect; }
    pub fn screen(&self) -> Rect { self.screen }

    fn push_event(&mut self, event: Event) {
        let next = (self.event_head + 1) % MAX_EVENTS;
        if next == self.event_tail {
            self.event_tail = (self.event_tail + 1) % MAX_EVENTS; // drop oldest
        }
        self.events[self.event_head] = Some(event);
        self.event_head = next;
    }

    pub fn next_event(&mut self) -> Option<Event> {
        let event = self.events[self.event_tail];
        if event.is_some() {
            self.events[self.event_tail] = None;
            self.event_tail = (self.event_tail + 1) % MAX_EVENTS;
        }
        event
    }

    fn find(&self, id: &str) -> Option<usize> {
        for (index, slot) in self.slots.iter().enumerate() {
            if let Some(widget) = slot {
                if widget.id.matches(id) {
                    return Some(index);
                }
            }
        }
        None
    }

    fn free_slot(&self) -> Option<usize> {
        for (index, slot) in self.slots.iter().enumerate() {
            if slot.is_none() {
                return Some(index);
            }
        }
        None
    }

    pub fn get_component(&self, id: &str) -> Option<&Widget> {
        self.find(id).and_then(|index| self.slots[index].as_ref())
    }

    pub fn get_component_mut(&mut self, id: &str) -> Option<&mut Widget> {
        match self.find(id) {
            Some(index) => self.slots[index].as_mut(),
            None => None,
        }
    }

    /// ID of a component slot (`""` when the slot is empty).
    pub fn get_id(&self, index: usize) -> &str {
        match self.slots.get(index).and_then(|slot| slot.as_ref()) {
            Some(widget) => widget.id.as_str(),
            None => "",
        }
    }

    pub fn last_used_id(&self) -> &str {
        self.last_used_id.as_str()
    }

    pub fn is_dynamic(&self, id: &str) -> bool {
        self.find(id).is_some()
    }

    /// Iterates registered IDs in slot order.
    pub fn used_ids(&self) -> UsedIds<'_> {
        UsedIds { slots: &self.slots, index: 0 }
    }

    /// Creates a component under `parent` (`None` = screen root).
    pub fn create(&mut self, parent: Option<&str>, type_name: &str, id: &str)
        -> Result<(), Error>
    {
        let kind = Kind::from_name(type_name).ok_or(Error::InvalidComponent)?;
        if id.is_empty() {
            return Err(Error::MissingId);
        }
        if self.find(id).is_some() {
            return Err(Error::DuplicateId);
        }
        let parent_id = match parent {
            Some(parent) => {
                let index = self.find(parent).ok_or(Error::InvalidParent)?;
                let widget = self.slots[index].as_ref().ok_or(Error::InvalidParent)?;
                if !widget.kind.is_arrangement() {
                    return Err(Error::InvalidParent);
                }
                widget.id
            }
            None => Id::new(),
        };
        let slot = self.free_slot().ok_or(Error::NoSpace)?;
        let widget = Widget::new(kind, Id::from(id), parent_id);
        self.slots[slot] = Some(widget);
        self.last_used_id = Id::from(id);
        self.push_event(Event::ComponentBuilt { id: Id::from(id), kind });
        Ok(())
    }

    /// Creates a component and returns its auto-generated ID when `id` is
    /// empty (the original's `Create` + `CreateSync` behaviour).
    pub fn create_sync(&mut self, parent: Option<&str>, type_name: &str, id: &str)
        -> Result<Id, Error>
    {
        let actual = if id.trim().is_empty() { self.generate_id() } else { Id::from(id) };
        let mut buffer = [0u8; MAX_ID];
        let text = actual.as_str().as_bytes();
        buffer[..text.len()].copy_from_slice(text);
        let actual_str = core::str::from_utf8(&buffer[..text.len()]).unwrap_or("");
        self.create(parent, type_name, actual_str)?;
        Ok(actual)
    }

    /// Creates a component in the single ephemeral slot: it is drawable but
    /// not registered by ID (the original returns an unmanaged view).
    pub fn create_ephemeral(&mut self, parent: Option<&str>, type_name: &str)
        -> Result<(), Error>
    {
        let kind = Kind::from_name(type_name).ok_or(Error::InvalidComponent)?;
        let parent_id = match parent {
            Some(parent) => {
                let index = self.find(parent).ok_or(Error::InvalidParent)?;
                let widget = self.slots[index].as_ref().ok_or(Error::InvalidParent)?;
                if !widget.kind.is_arrangement() {
                    return Err(Error::InvalidParent);
                }
                widget.id
            }
            None => Id::new(),
        };
        self.ephemeral = Some(Widget::new(kind, Id::new(), parent_id));
        Ok(())
    }

    pub fn ephemeral(&self) -> Option<&Widget> {
        self.ephemeral.as_ref()
    }

    /// Deterministic unique ID (`dc-<hex>`), the no-entropy counterpart of
    /// the original's UUID.
    pub fn generate_id(&mut self) -> Id {
        loop {
            self.id_counter = self.id_counter.wrapping_add(1);
            let counter = self.id_counter;
            let mut digits = [0u8; 8];
            let mut value = counter;
            let mut count = 0;
            loop {
                digits[count] = b"0123456789abcdef"[(value % 16) as usize];
                value /= 16;
                count += 1;
                if value == 0 {
                    break;
                }
            }
            let mut text = [0u8; MAX_ID];
            text[0] = b'd';
            text[1] = b'c';
            text[2] = b'-';
            for i in 0..count {
                text[3 + i] = digits[count - 1 - i];
            }
            let candidate = core::str::from_utf8(&text[..3 + count]).unwrap_or("");
            if self.find(candidate).is_none() {
                return Id::from(candidate);
            }
        }
    }

    /// The original's `ChangeId`: substring replacement across every ID.
    pub fn change_id(&mut self, id: &str, new_id: &str) -> Result<(), Error> {
        if self.find(id).is_none() || self.find(new_id).is_some() {
            return Err(Error::IdTaken);
        }
        for slot in self.slots.iter_mut() {
            if let Some(widget) = slot {
                let current = widget.id.as_str();
                if current.contains(id) {
                    let mut buffer = [0u8; MAX_ID * 2];
                    let mut len = 0;
                    let mut rest = current;
                    while let Some(pos) = rest.find(id) {
                        let prefix = &rest[..pos];
                        for &b in prefix.as_bytes() {
                            buffer[len] = b;
                            len += 1;
                        }
                        for &b in new_id.as_bytes() {
                            buffer[len] = b;
                            len += 1;
                        }
                        rest = &rest[pos + id.len()..];
                    }
                    for &b in rest.as_bytes() {
                        buffer[len] = b;
                        len += 1;
                    }
                    widget.id = Id::from(core::str::from_utf8(&buffer[..len]).unwrap_or(""));
                }
            }
        }
        Ok(())
    }

    /// The original's `ReplaceId`: exact ID replacement.
    pub fn replace_id(&mut self, id: &str, new_id: &str) -> Result<(), Error> {
        if self.find(id).is_none() || self.find(new_id).is_some() {
            return Err(Error::IdTaken);
        }
        let index = self.find(id).ok_or(Error::MissingId)?;
        if let Some(widget) = self.slots[index].as_mut() {
            widget.id = Id::from(new_id);
        }
        Ok(())
    }

    /// Removes a registered component; its ID becomes reusable.
    pub fn remove(&mut self, id: &str) {
        if let Some(index) = self.find(id) {
            self.slots[index] = None;
        }
    }

    /// Removes any component (registered or ephemeral).
    pub fn remove_component(&mut self, id: &str) {
        self.remove(id);
        if let Some(widget) = self.ephemeral.as_ref() {
            if widget.id.matches(id) {
                self.ephemeral = None;
            }
        }
    }

    /// Moves a component under another arrangement.
    pub fn move_to(&mut self, arrangement: &str, id: &str) -> Result<(), Error> {
        let parent_index = self.find(arrangement).ok_or(Error::InvalidParent)?;
        let parent_id = self.slots[parent_index].as_ref().ok_or(Error::InvalidParent)?.id;
        let kind = self.slots[parent_index].as_ref().ok_or(Error::InvalidParent)?.kind;
        if !kind.is_arrangement() {
            return Err(Error::InvalidParent);
        }
        let index = self.find(id).ok_or(Error::MissingId)?;
        let widget = self.slots[index].as_mut().ok_or(Error::MissingId)?;
        widget.parent = parent_id;
        Ok(())
    }

    /// 1-based order among siblings (0 when unparented).
    pub fn get_order(&self, id: &str) -> i32 {
        let index = match self.find(id) {
            Some(index) => index,
            None => return 0,
        };
        let widget = match self.slots[index].as_ref() {
            Some(widget) => widget,
            None => return 0,
        };
        if widget.parent.is_empty() {
            return 0;
        }
        let mut order = 0;
        for slot in self.slots.iter() {
            if let Some(other) = slot {
                if other.parent == widget.parent {
                    order += 1;
                    if other.id == widget.id {
                        break;
                    }
                }
            }
        }
        order
    }

    /// Moves a component to a 1-based position among its siblings
    /// (0 = to the end, like the original).
    pub fn set_order(&mut self, id: &str, position: i32) -> Result<(), Error> {
        let index = self.find(id).ok_or(Error::MissingId)?;
        let parent = self.slots[index].as_ref().ok_or(Error::MissingId)?.parent;
        let mut list = [usize::MAX; MAX_COMPONENTS];
        let mut count = 0;
        for (i, slot) in self.slots.iter().enumerate() {
            if let Some(widget) = slot {
                if widget.parent == parent {
                    list[count] = i;
                    count += 1;
                }
            }
        }
        if count == 0 {
            return Ok(());
        }
        let mut current = 0;
        for i in 0..count {
            if list[i] == index {
                current = i;
            }
        }
        let want = if position <= 0 {
            count - 1
        } else {
            (position as usize - 1).min(count - 1)
        };
        if want > current {
            for i in current..want {
                self.slots.swap(list[i], list[i + 1]);
            }
        } else if want < current {
            for i in (want..current).rev() {
                self.slots.swap(list[i], list[i + 1]);
            }
        }
        Ok(())
    }

    pub fn get_property(&self, id: &str, name: &str) -> Option<Value> {
        self.get_component(id).and_then(|widget| widget.get(name))
    }

    pub fn set_property(&mut self, id: &str, name: &str, value: Value) -> Result<(), Error> {
        let widget = self.get_component_mut(id).ok_or(Error::MissingId)?;
        widget.set(name, value)?;
        self.push_event(Event::PropertyChanged { id: Id::from(id), name: Text::from(name) });
        Ok(())
    }

    pub fn invoke(&mut self, id: &str, name: &str, args: &[Value]) -> Result<Value, Error> {
        let index = self.find(id).ok_or(Error::MissingId)?;
        let kind = self.slots[index].as_ref().ok_or(Error::MissingId)?.kind;
        let supported = kind.meta().functions.iter().any(|f| f.name.eq_ignore_ascii_case(name));
        if !supported {
            return Err(Error::InvalidProperty);
        }
        let widget_id = self.slots[index].as_ref().ok_or(Error::MissingId)?.id;
        if name.eq_ignore_ascii_case("PerformClick") {
            self.push_event(Event::WidgetEvent { id: widget_id, name: Text::from("Clicked") });
            Ok(Value::Bool(true))
        } else if name.eq_ignore_ascii_case("Toggle") {
            let toggled = {
                let widget = self.slots[index].as_mut().ok_or(Error::MissingId)?;
                let checked = widget.get("Checked").unwrap_or(Value::Bool(false)).as_bool();
                widget.set("Checked", Value::Bool(!checked))?;
                !checked
            };
            self.push_event(Event::WidgetEvent { id: widget_id, name: Text::from("Changed") });
            Ok(Value::Bool(toggled))
        } else if name.eq_ignore_ascii_case("SetValue") {
            let raw = args.first().copied().unwrap_or(Value::Int(0)).as_int();
            {
                let widget = self.slots[index].as_mut().ok_or(Error::MissingId)?;
                widget.set("Value", Value::Int(raw))?;
            }
            self.push_event(Event::WidgetEvent { id: widget_id, name: Text::from("PositionChanged") });
            Ok(Value::Int(raw))
        } else if name.eq_ignore_ascii_case("Clear") {
            {
                let widget = self.slots[index].as_mut().ok_or(Error::MissingId)?;
                widget.set("Text", Value::Text(Text::new()))?;
            }
            self.push_event(Event::WidgetEvent { id: widget_id, name: Text::from("TextChanged") });
            Ok(Value::Text(Text::new()))
        } else {
            Err(Error::InvalidProperty)
        }
    }

    // ------------------------------------------------------------- schema

    /// Applies a JSON template like the original `Schema` block:
    /// `metadata-version` must be 1, every key in `keys` must be present in
    /// `params` exactly once (the AI2 YailList offset does not exist here),
    /// `{key}` placeholders are replaced in ids, types, property names and
    /// string values, and components are created depth-first. Returns the
    /// number of components created.
    pub fn schema(&mut self, template: &str, params: &[(&str, &str)]) -> Result<u32, Error> {
        let json = Json::parse(template)?;
        let root = json.root();
        let version = json.member(root, "metadata-version").ok_or(Error::SchemaVersion)?;
        let version_ok = match json.kind(version) {
            JsonKind::Number => json.number(version) == 1,
            JsonKind::String => json.text(version) == Some("1"),
            _ => false,
        };
        if !version_ok {
            return Err(Error::SchemaVersion);
        }
        let name = json.member(root, "name").and_then(|n| json.text(n)).unwrap_or("");
        let mut keys = [""; MAX_SCHEMA_PARAMS];
        let mut key_count = 0;
        if let Some(keys_node) = json.member(root, "keys") {
            let mut item = json.first(keys_node);
            while let Some(node) = item {
                if key_count >= MAX_SCHEMA_PARAMS {
                    return Err(Error::Overflow);
                }
                keys[key_count] = json.text(node).ok_or(Error::Json)?;
                key_count += 1;
                item = json.next(node);
            }
        }
        if key_count != params.len() {
            return Err(Error::SchemaParamCount);
        }
        let components = json.member(root, "components").ok_or(Error::SchemaEmpty)?;
        let mut created = 0u32;
        let mut item = json.first(components);
        while let Some(node) = item {
            created += self.schema_component(&json, node, Id::new(), &keys[..key_count], params)?;
            item = json.next(node);
        }
        if created == 0 {
            return Err(Error::SchemaEmpty);
        }
        self.push_event(Event::SchemaCreated {
            name: Text::from(name),
            parameter_count: params.len() as u8,
        });
        Ok(created)
    }

    fn schema_component(&mut self, json: &Json, node: usize, parent: Id,
                        keys: &[&str], params: &[(&str, &str)]) -> Result<u32, Error> {
        let id_text = json.member(node, "id").and_then(|n| json.text(n)).ok_or(Error::Json)?;
        let type_text = json.member(node, "type").and_then(|n| json.text(n)).ok_or(Error::Json)?;
        let mut id_buf = [0u8; MAX_ID];
        let id = substitute(id_text, keys, params, &mut id_buf)?;
        let mut type_buf = [0u8; MAX_ID];
        let type_name = substitute(type_text, keys, params, &mut type_buf)?;
        let parent_arg = if parent.is_empty() { None } else { Some(parent.as_str()) };
        self.create(parent_arg, type_name, id)?;
        let component_id = Id::from(id);

        if let Some(props) = json.member(node, "properties") {
            let mut item = json.first(props);
            while let Some(prop_node) = item {
                let key = json.key(prop_node).ok_or(Error::Json)?;
                let mut name_buf = [0u8; MAX_NAME];
                let name = substitute(key, keys, params, &mut name_buf)?;
                let declared = self.get_component(id)
                    .and_then(|widget| widget.kind.meta().properties.iter()
                        .find(|m| m.name.eq_ignore_ascii_case(name)))
                    .map(|m| m.kind)
                    .ok_or(Error::InvalidProperty)?;
                let raw = json.value_text(prop_node).ok_or(Error::Json)?;
                let mut value_buf = [0u8; MAX_TEXT];
                let raw = substitute(raw, keys, params, &mut value_buf)?;
                let value = Value::parse(declared, raw)?;
                self.set_property(id, name, value)?;
                item = json.next(prop_node);
            }
        }

        let mut created = 1u32;
        if let Some(children) = json.member(node, "components") {
            let mut item = json.first(children);
            while let Some(child) = item {
                created += self.schema_component(json, child, component_id, keys, params)?;
                item = json.next(child);
            }
        }
        Ok(created)
    }

    // ------------------------------------------------------------- layout

    /// Computes rectangles: top-level components stack vertically in the
    /// screen; Row/Column/Card arrangements stack their children.
    pub fn layout(&mut self) {
        let screen = self.screen;
        self.layout_parent(Id::new(), screen, true);
    }

    fn layout_parent(&mut self, parent: Id, area: Rect, vertical: bool) {
        let margin = 12;
        let mut cursor = area.y + margin;
        let mut x_cursor = area.x + margin;
        let inner_w = area.w - margin * 2;
        for i in 0..MAX_COMPONENTS {
            let matches = match self.slots[i].as_ref() {
                Some(widget) => widget.parent == parent,
                None => false,
            };
            if !matches {
                continue;
            }
            let kind = self.slots[i].as_ref().map(|w| w.kind).unwrap_or(Kind::Label);
            let mut height = kind.preferred_height();
            if kind.is_arrangement() {
                let child_count = self.children_count(self.slots[i].as_ref().map(|w| w.id).unwrap_or_default());
                let gap = self.slots[i].as_ref()
                    .and_then(|w| w.get("Gap")).map(|v| v.as_int()).unwrap_or(8);
                height = child_count as i32 * (56 + gap) + margin * 2;
            }
            let rect = if vertical {
                let r = Rect { x: area.x + margin, y: cursor, w: inner_w, h: height };
                cursor += height + 8;
                r
            } else {
                let w = inner_w / 2;
                let r = Rect { x: x_cursor, y: area.y + margin, w, h: height };
                x_cursor += w + 8;
                r
            };
            if let Some(widget) = self.slots[i].as_mut() {
                widget.rect = rect;
            }
            let child_id = match self.slots[i].as_ref() {
                Some(widget) => widget.id,
                None => continue,
            };
            let child_vertical = kind != Kind::Row;
            self.layout_parent(child_id, rect, child_vertical);
        }
    }

    fn children_count(&self, parent: Id) -> usize {
        self.slots.iter().flatten().filter(|w| w.parent == parent).count()
    }

    // --------------------------------------------------------------- draw

    pub fn draw(&self, renderer: &mut dyn Renderer) {
        self.draw_parent(renderer, Id::new());
    }

    fn draw_parent(&self, renderer: &mut dyn Renderer, parent: Id) {
        for slot in self.slots.iter() {
            let widget = match slot {
                Some(widget) => widget,
                None => continue,
            };
            if widget.parent != parent {
                continue;
            }
            self.draw_widget(renderer, widget);
            if widget.kind.is_arrangement() {
                self.draw_parent(renderer, widget.id);
            }
        }
    }

    fn draw_widget(&self, renderer: &mut dyn Renderer, widget: &Widget) {
        let visible = widget.get("Visible").map(|v| v.as_bool()).unwrap_or(true);
        if !visible {
            return;
        }
        let background = widget.get("BackgroundColor")
            .map(|v| match v { Value::Colour(c) => c, _ => 0xFFFF }).unwrap_or(0xFFFF);
        let text_colour = widget.get("TextColor")
            .map(|v| match v { Value::Colour(c) => c, _ => 0x0000 }).unwrap_or(0x0000);
        let text = widget.get("Text").map(|v| v.as_text()).unwrap_or_else(Text::new);
        let font = widget.get("FontSize").map(|v| v.as_int().max(8) as u32).unwrap_or(24);
        let radius = widget.get("CornerRadius").map(|v| v.as_int()).unwrap_or(8);
        match widget.kind {
            Kind::Button => {
                renderer.rect(widget.rect, radius, background);
                let w = renderer.text_width(text.as_str(), font);
                renderer.text(widget.rect.x + (widget.rect.w - w) / 2,
                              widget.rect.y + (widget.rect.h - font as i32) / 2,
                              text.as_str(), font, true, text_colour, background);
            }
            Kind::Label => {
                renderer.text(widget.rect.x, widget.rect.y, text.as_str(), font, false,
                              text_colour, background);
            }
            Kind::Card => {
                renderer.rect(widget.rect, radius, background);
            }
            Kind::Checkbox => {
                let checked = widget.get("Checked").map(|v| v.as_bool()).unwrap_or(false);
                let box_rect = Rect { x: widget.rect.x, y: widget.rect.y + 8, w: 32, h: 32 };
                renderer.rect(box_rect, 6, background);
                if checked {
                    let inner = Rect { x: box_rect.x + 8, y: box_rect.y + 8, w: 16, h: 16 };
                    renderer.rect(inner, 4, text_colour);
                }
                renderer.text(widget.rect.x + 44, widget.rect.y + 8, text.as_str(), font,
                              false, text_colour, background);
            }
            Kind::Slider => {
                let track = Rect { x: widget.rect.x, y: widget.rect.y + 24, w: widget.rect.w, h: 8 };
                renderer.rect(track, 4, background);
                let value = widget.get("Value").map(|v| v.as_int()).unwrap_or(0);
                let min = widget.get("MinValue").map(|v| v.as_int()).unwrap_or(0);
                let max = widget.get("MaxValue").map(|v| v.as_int()).unwrap_or(100);
                let span = if max > min { max - min } else { 1 };
                let knob_x = track.x + (track.w - 24) * (value - min).clamp(0, span) / span;
                renderer.rect(Rect { x: knob_x, y: widget.rect.y + 16, w: 24, h: 24 }, 12, text_colour);
            }
            Kind::TextBox => {
                renderer.rect(widget.rect, radius, background);
                let hint = widget.get("Hint").map(|v| v.as_text()).unwrap_or_else(Text::new);
                let shown = if text.as_str().is_empty() { hint } else { text };
                renderer.text(widget.rect.x + 12, widget.rect.y + (widget.rect.h - font as i32) / 2,
                              shown.as_str(), font, false, text_colour, background);
            }
            Kind::Row | Kind::Column => {}
        }
    }
}

impl Default for DynamicComponents {
    fn default() -> Self {
        Self::new()
    }
}

pub struct UsedIds<'a> {
    slots: &'a [Option<Widget>; MAX_COMPONENTS],
    index: usize,
}

impl<'a> Iterator for UsedIds<'a> {
    type Item = &'a str;

    fn next(&mut self) -> Option<Self::Item> {
        while self.index < MAX_COMPONENTS {
            let slot = &self.slots[self.index];
            self.index += 1;
            if let Some(widget) = slot {
                return Some(widget.id.as_str());
            }
        }
        None
    }
}

// -------------------------------------------------------------- json

pub const MAX_JSON_NODES: usize = 256;

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum JsonKind {
    Null,
    Bool,
    Number,
    String,
    Array,
    Object,
}

#[derive(Clone, Copy)]
struct JsonNode {
    kind: JsonKind,
    key: (u16, u16),
    text: (u16, u16),
    number: i32,
    boolean: bool,
    first: u16,
    next: u16,
}

impl JsonNode {
    const EMPTY: JsonNode = JsonNode {
        kind: JsonKind::Null,
        key: (0, 0),
        text: (0, 0),
        number: 0,
        boolean: false,
        first: u16::MAX,
        next: u16::MAX,
    };
}

/// Small allocation-free JSON reader for schema templates (objects, arrays,
/// strings without escapes, int numbers, bool, null).
pub struct Json<'a> {
    src: &'a str,
    nodes: [JsonNode; MAX_JSON_NODES],
    count: usize,
    root: usize,
}

impl<'a> Json<'a> {
    pub fn parse(src: &'a str) -> Result<Self, Error> {
        let mut json = Json {
            src,
            nodes: [JsonNode::EMPTY; MAX_JSON_NODES],
            count: 0,
            root: 0,
        };
        let mut pos = 0usize;
        json.skip(&mut pos);
        json.root = json.parse_value(&mut pos)?;
        Ok(json)
    }

    pub fn root(&self) -> usize {
        self.root
    }

    pub fn kind(&self, node: usize) -> JsonKind {
        self.nodes.get(node).map(|n| n.kind).unwrap_or(JsonKind::Null)
    }

    pub fn text(&self, node: usize) -> Option<&'a str> {
        let n = self.nodes.get(node)?;
        if n.kind != JsonKind::String {
            return None;
        }
        self.src.get(n.text.0 as usize..n.text.1 as usize)
    }

    pub fn number(&self, node: usize) -> i32 {
        self.nodes.get(node).map(|n| n.number).unwrap_or(0)
    }

    pub fn key(&self, node: usize) -> Option<&'a str> {
        let n = self.nodes.get(node)?;
        self.src.get(n.key.0 as usize..n.key.1 as usize)
    }

    /// Text of a string/number/bool member (numbers keep their source text).
    pub fn value_text(&self, node: usize) -> Option<&'a str> {
        let n = self.nodes.get(node)?;
        match n.kind {
            JsonKind::String | JsonKind::Number => {
                self.src.get(n.text.0 as usize..n.text.1 as usize)
            }
            JsonKind::Bool => Some(if n.boolean { "true" } else { "false" }),
            _ => None,
        }
    }

    pub fn first(&self, node: usize) -> Option<usize> {
        let first = self.nodes.get(node)?.first;
        if first == u16::MAX {
            None
        } else {
            Some(first as usize)
        }
    }

    pub fn next(&self, node: usize) -> Option<usize> {
        let next = self.nodes.get(node)?.next;
        if next == u16::MAX {
            None
        } else {
            Some(next as usize)
        }
    }

    pub fn member(&self, node: usize, key: &str) -> Option<usize> {
        if self.kind(node) != JsonKind::Object {
            return None;
        }
        let mut item = self.first(node);
        while let Some(child) = item {
            if self.key(child) == Some(key) {
                return Some(child);
            }
            item = self.next(child);
        }
        None
    }

    fn skip(&self, pos: &mut usize) {
        let bytes = self.src.as_bytes();
        while *pos < bytes.len() {
            let c = bytes[*pos];
            if c == b' ' || c == b'\t' || c == b'\r' || c == b'\n' {
                *pos += 1;
            } else {
                break;
            }
        }
    }

    fn new_node(&mut self, kind: JsonKind) -> Result<usize, Error> {
        if self.count >= MAX_JSON_NODES {
            return Err(Error::Overflow);
        }
        let index = self.count;
        self.nodes[index] = JsonNode { kind, ..JsonNode::EMPTY };
        self.count += 1;
        Ok(index)
    }

    fn link(&mut self, parent: usize, child: usize) {
        if self.nodes[parent].first == u16::MAX {
            self.nodes[parent].first = child as u16;
            return;
        }
        let mut last = self.nodes[parent].first as usize;
        loop {
            let next = self.nodes[last].next;
            if next == u16::MAX {
                break;
            }
            last = next as usize;
        }
        self.nodes[last].next = child as u16;
    }

    fn parse_value(&mut self, pos: &mut usize) -> Result<usize, Error> {
        self.skip(pos);
        let bytes = self.src.as_bytes();
        let c = *bytes.get(*pos).ok_or(Error::Json)?;
        if c == b'{' || c == b'[' {
            let object = c == b'{';
            *pos += 1;
            let node = self.new_node(if object { JsonKind::Object } else { JsonKind::Array })?;
            loop {
                self.skip(pos);
                let next = *bytes.get(*pos).ok_or(Error::Json)?;
                if (object && next == b'}') || (!object && next == b']') {
                    *pos += 1;
                    break;
                }
                if !object {
                    let child = self.parse_value(pos)?;
                    self.link(node, child);
                } else {
                    self.skip(pos);
                    if *bytes.get(*pos).ok_or(Error::Json)? != b'"' {
                        return Err(Error::Json);
                    }
                    let (start, end) = self.parse_string(pos)?;
                    self.skip(pos);
                    if *bytes.get(*pos).ok_or(Error::Json)? != b':' {
                        return Err(Error::Json);
                    }
                    *pos += 1;
                    let child = self.parse_value(pos)?;
                    self.nodes[child].key = (start as u16, end as u16);
                    self.link(node, child);
                }
                self.skip(pos);
                let separator = *bytes.get(*pos).ok_or(Error::Json)?;
                if separator == b',' {
                    *pos += 1;
                }
            }
            Ok(node)
        } else if c == b'"' {
            let (start, end) = self.parse_string(pos)?;
            let node = self.new_node(JsonKind::String)?;
            self.nodes[node].text = (start as u16, end as u16);
            Ok(node)
        } else if c == b't' || c == b'f' {
            let literal = if c == b't' { "true" } else { "false" };
            if !self.src[*pos..].starts_with(literal) {
                return Err(Error::Json);
            }
            *pos += literal.len();
            let node = self.new_node(JsonKind::Bool)?;
            self.nodes[node].boolean = c == b't';
            Ok(node)
        } else if c == b'n' {
            if !self.src[*pos..].starts_with("null") {
                return Err(Error::Json);
            }
            *pos += 4;
            self.new_node(JsonKind::Null)
        } else if c == b'-' || c.is_ascii_digit() {
            let start = *pos;
            let mut value = 0i32;
            let mut negative = false;
            if c == b'-' {
                negative = true;
                *pos += 1;
            }
            while *pos < bytes.len() && bytes[*pos].is_ascii_digit() {
                value = value.wrapping_mul(10).wrapping_add((bytes[*pos] - b'0') as i32);
                *pos += 1;
            }
            let node = self.new_node(JsonKind::Number)?;
            self.nodes[node].number = if negative { -value } else { value };
            self.nodes[node].text = (start as u16, *pos as u16);
            Ok(node)
        } else {
            Err(Error::Json)
        }
    }

    fn parse_string(&mut self, pos: &mut usize) -> Result<(usize, usize), Error> {
        let bytes = self.src.as_bytes();
        if *bytes.get(*pos).ok_or(Error::Json)? != b'"' {
            return Err(Error::Json);
        }
        *pos += 1;
        let start = *pos;
        while *pos < bytes.len() {
            let c = bytes[*pos];
            if c == b'"' {
                let end = *pos;
                *pos += 1;
                return Ok((start, end));
            }
            if c == b'\\' {
                // Escapes are not needed by the schema format; refuse them
                // rather than returning the raw text.
                return Err(Error::Json);
            }
            *pos += 1;
        }
        Err(Error::Json)
    }
}

/// Replaces `{key}` placeholders from `params` into `out`.
pub fn substitute<'b>(text: &str, keys: &[&str], params: &[(&str, &str)],
                      out: &'b mut [u8]) -> Result<&'b str, Error> {
    let mut len = 0usize;
    let mut rest = text;
    while !rest.is_empty() {
        let open = match rest.find('{') {
            Some(open) => open,
            None => {
                push_bytes(out, &mut len, rest.as_bytes())?;
                break;
            }
        };
        push_bytes(out, &mut len, rest[..open].as_bytes())?;
        let close = match rest[open..].find('}') {
            Some(close) => open + close,
            None => {
                push_bytes(out, &mut len, rest[open..].as_bytes())?;
                break;
            }
        };
        let key = &rest[open + 1..close];
        let mut replaced = false;
        for (index, candidate) in keys.iter().enumerate() {
            if *candidate == key {
                push_bytes(out, &mut len, params[index].1.as_bytes())?;
                replaced = true;
                break;
            }
        }
        if !replaced {
            push_bytes(out, &mut len, rest[open..=close].as_bytes())?;
        }
        rest = &rest[close + 1..];
    }
    core::str::from_utf8(&out[..len]).map_err(|_| Error::Json)
}

fn push_bytes(out: &mut [u8], len: &mut usize, bytes: &[u8]) -> Result<(), Error> {
    if *len + bytes.len() > out.len() {
        return Err(Error::Overflow);
    }
    out[*len..*len + bytes.len()].copy_from_slice(bytes);
    *len += bytes.len();
    Ok(())
}
