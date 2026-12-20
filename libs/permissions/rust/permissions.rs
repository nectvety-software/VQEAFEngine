//! permissions.rs - `no_std` reference implementation of the QEAF permission
//! catalog and policy helpers (`framework/application_api/qeaf_permissions.h`).
//!
//! LinuxViolet grants only what the manifest declares; ABI v10 exposes seven
//! capabilities (display, input, storage read/write, media read, internet,
//! system overlay).
//! The catalog also models camera, microphone, location, notifications,
//! nearby devices, media collections, contacts, calendar, phone and SMS for a
//! future OS surface. Those entries carry bit 0: `available()` is false and
//! `granted()` never invents a grant.

pub const UI_DISPLAY: u32 = 1 << 0;
pub const STORAGE_READ: u32 = 1 << 1;
pub const STORAGE_WRITE_APP: u32 = 1 << 2;
pub const INPUT_RECEIVE: u32 = 1 << 3;
pub const MEDIA_READ: u32 = 1 << 4;
pub const NET_INTERNET: u32 = 1 << 5;
pub const UI_OVERLAY: u32 = 1 << 6;

pub const CLASS_INSTALL: u8 = 0;
pub const CLASS_RUNTIME: u8 = 1;
pub const CLASS_SPECIAL: u8 = 2;

pub const GROUP_DISPLAY: u8 = 0;
pub const GROUP_STORAGE: u8 = 1;
pub const GROUP_INPUT: u8 = 2;
pub const GROUP_MEDIA: u8 = 3;
pub const GROUP_NETWORK: u8 = 4;
pub const GROUP_CAMERA: u8 = 5;
pub const GROUP_MICROPHONE: u8 = 6;
pub const GROUP_LOCATION: u8 = 7;
pub const GROUP_NOTIFICATIONS: u8 = 8;
pub const GROUP_NEARBY: u8 = 9;
pub const GROUP_CONTACTS: u8 = 10;
pub const GROUP_CALENDAR: u8 = 11;
pub const GROUP_PHONE: u8 = 12;
pub const GROUP_SMS: u8 = 13;
pub const GROUP_SPECIAL: u8 = 14;

pub const AUTO_RESET_DAYS: u32 = 90;

#[derive(Clone, Copy)]
pub struct PermInfo {
    pub name: &'static str,
    // The label is data for settings UIs; the trace only compares policy.
    #[allow(dead_code)]
    pub label: &'static str,
    pub bit: u32,
    pub group: u8,
    pub class: u8,
    pub one_time: bool,
    pub indicator: bool,
}

pub static CATALOG: &[PermInfo] = &[
    PermInfo { name: "ui.display", label: "Hiển thị", bit: UI_DISPLAY,
               group: GROUP_DISPLAY, class: CLASS_INSTALL,
               one_time: false, indicator: false },
    PermInfo { name: "input.receive", label: "Nhận thao tác", bit: INPUT_RECEIVE,
               group: GROUP_INPUT, class: CLASS_INSTALL,
               one_time: false, indicator: false },
    PermInfo { name: "storage.read", label: "Đọc bộ nhớ", bit: STORAGE_READ,
               group: GROUP_STORAGE, class: CLASS_RUNTIME,
               one_time: false, indicator: false },
    PermInfo { name: "storage.write.app", label: "Ghi dữ liệu app",
               bit: STORAGE_WRITE_APP, group: GROUP_STORAGE,
               class: CLASS_RUNTIME, one_time: false, indicator: false },
    PermInfo { name: "media.read", label: "Đọc media", bit: MEDIA_READ,
               group: GROUP_MEDIA, class: CLASS_RUNTIME,
               one_time: false, indicator: false },
    PermInfo { name: "net.internet", label: "Internet", bit: NET_INTERNET,
               group: GROUP_NETWORK, class: CLASS_RUNTIME,
               one_time: false, indicator: false },
    PermInfo { name: "ui.overlay", label: "Lớp phủ hệ thống", bit: UI_OVERLAY,
               group: GROUP_DISPLAY, class: CLASS_INSTALL,
               one_time: false, indicator: false },

    // Modelled for a future OS surface; bit 0 means ABI v10 cannot grant it.
    PermInfo { name: "camera", label: "Máy ảnh", bit: 0,
               group: GROUP_CAMERA, class: CLASS_RUNTIME,
               one_time: true, indicator: true },
    PermInfo { name: "record_audio", label: "Micrô", bit: 0,
               group: GROUP_MICROPHONE, class: CLASS_RUNTIME,
               one_time: true, indicator: true },
    PermInfo { name: "location.fine", label: "Vị trí chính xác", bit: 0,
               group: GROUP_LOCATION, class: CLASS_RUNTIME,
               one_time: true, indicator: false },
    PermInfo { name: "location.coarse", label: "Vị trí gần đúng", bit: 0,
               group: GROUP_LOCATION, class: CLASS_RUNTIME,
               one_time: true, indicator: false },
    PermInfo { name: "background.location", label: "Vị trí nền", bit: 0,
               group: GROUP_LOCATION, class: CLASS_SPECIAL,
               one_time: false, indicator: false },
    PermInfo { name: "post_notifications", label: "Thông báo", bit: 0,
               group: GROUP_NOTIFICATIONS, class: CLASS_RUNTIME,
               one_time: false, indicator: false },
    PermInfo { name: "nearby_devices", label: "Thiết bị ở gần", bit: 0,
               group: GROUP_NEARBY, class: CLASS_RUNTIME,
               one_time: false, indicator: false },
    PermInfo { name: "read_media_images", label: "Đọc ảnh", bit: 0,
               group: GROUP_MEDIA, class: CLASS_RUNTIME,
               one_time: false, indicator: false },
    PermInfo { name: "read_media_video", label: "Đọc video", bit: 0,
               group: GROUP_MEDIA, class: CLASS_RUNTIME,
               one_time: false, indicator: false },
    PermInfo { name: "read_media_audio", label: "Đọc âm thanh", bit: 0,
               group: GROUP_MEDIA, class: CLASS_RUNTIME,
               one_time: false, indicator: false },
    PermInfo { name: "contacts.read", label: "Danh bạ", bit: 0,
               group: GROUP_CONTACTS, class: CLASS_RUNTIME,
               one_time: false, indicator: false },
    PermInfo { name: "calendar.read", label: "Lịch", bit: 0,
               group: GROUP_CALENDAR, class: CLASS_RUNTIME,
               one_time: false, indicator: false },
    PermInfo { name: "call_log.read", label: "Nhật ký cuộc gọi", bit: 0,
               group: GROUP_PHONE, class: CLASS_RUNTIME,
               one_time: false, indicator: false },
    PermInfo { name: "sms.read", label: "SMS", bit: 0,
               group: GROUP_SMS, class: CLASS_RUNTIME,
               one_time: false, indicator: false },
    PermInfo { name: "settings.accessibility", label: "Trợ năng", bit: 0,
               group: GROUP_SPECIAL, class: CLASS_SPECIAL,
               one_time: false, indicator: false },
    PermInfo { name: "manage.external_storage", label: "Quản lý bộ nhớ", bit: 0,
               group: GROUP_SPECIAL, class: CLASS_SPECIAL,
               one_time: false, indicator: false },
];

pub fn info(name: &str) -> Option<&'static PermInfo> {
    CATALOG.iter().find(|entry| entry.name == name)
}

pub fn mask(names: &[&str]) -> u32 {
    names.iter().fold(0, |mask, name| match info(name) {
        Some(entry) => mask | entry.bit,
        None => mask,
    })
}

pub fn granted(granted_mask: u32, name: &str) -> bool {
    match info(name) {
        Some(entry) if entry.bit != 0 => granted_mask & entry.bit != 0,
        _ => false,
    }
}

pub fn available(name: &str) -> bool {
    matches!(info(name), Some(entry) if entry.bit != 0)
}

pub fn class_name(class: u8) -> &'static str {
    match class {
        CLASS_INSTALL => "install",
        CLASS_RUNTIME => "runtime",
        CLASS_SPECIAL => "special",
        _ => "unknown",
    }
}

pub fn needs_dialog(name: &str) -> bool {
    matches!(info(name), Some(entry) if entry.bit != 0 && entry.class == CLASS_RUNTIME)
}

pub fn needs_settings(name: &str) -> bool {
    matches!(info(name), Some(entry) if entry.class == CLASS_SPECIAL)
}

pub fn is_one_time(name: &str) -> bool {
    matches!(info(name), Some(entry) if entry.one_time)
}

pub fn shows_indicator(name: &str) -> bool {
    matches!(info(name), Some(entry) if entry.indicator)
}

pub fn should_auto_reset(idle_days: u32) -> bool {
    idle_days >= AUTO_RESET_DAYS
}
