use core::ffi::{c_char, c_void, CStr};
#[cfg(not(qeapp_combined_crate))]
use core::fmt;
use core::ptr;

pub type LogUtf8Fn = Option<unsafe extern "C" fn(*const c_char)>;
pub type DrawTextFn = Option<unsafe extern "C" fn(i32, i32, *const c_char) -> i32>;
pub type RequestPermissionFn = Option<unsafe extern "C" fn(*const c_char) -> i32>;
pub type ReadFileFn =
    Option<unsafe extern "C" fn(*const c_char, *mut *mut c_void, *mut usize) -> i32>;
pub type FreeFn = Option<unsafe extern "C" fn(*mut c_void)>;
pub type BlitPixelsFn = Option<unsafe extern "C" fn(i32, i32, i32, i32, i32, *const u16) -> i32>;
pub type ReadFilePartFn =
    Option<unsafe extern "C" fn(*const c_char, u32, usize, *mut c_void) -> i32>;
pub type DrawTextWeightedFn = Option<unsafe extern "C" fn(i32, i32, *const c_char, u32) -> i32>;
pub type LayoutSplitWeightedFn =
    Option<unsafe extern "C" fn(i32, i32, i32, i32, u32, *const u32, u32, u32, *mut Rect) -> i32>;
pub type MeasureTextFn =
    Option<unsafe extern "C" fn(*const c_char, u32, *mut TextMetrics) -> i32>;
pub type DrawTextExFn =
    Option<unsafe extern "C" fn(i32, i32, *const c_char, u32, u32, u16, u16) -> i32>;
pub type FillRoundedRectFn =
    Option<unsafe extern "C" fn(i32, i32, i32, i32, i32, u16) -> i32>;
pub type DrawElevationFn =
    Option<unsafe extern "C" fn(i32, i32, i32, i32, i32, u32) -> i32>;
pub type WriteFileFn =
    Option<unsafe extern "C" fn(*const c_char, *const c_void, usize) -> i32>;
pub type ListDirFn =
    Option<unsafe extern "C" fn(*const c_char, *mut c_char, u32) -> i32>;
pub type RemoveFileFn = Option<unsafe extern "C" fn(*const c_char) -> i32>;
pub type NowMsFn = Option<unsafe extern "C" fn() -> u64>;
pub type ClipSetTextFn = Option<unsafe extern "C" fn(*const c_char) -> i32>;
pub type ClipSetUriFn = Option<unsafe extern "C" fn(*const c_char) -> i32>;
pub type ClipSetFileFn = Option<unsafe extern "C" fn(*const c_char) -> i32>;
pub type ClipPeekFn = Option<unsafe extern "C" fn(i32, *mut c_char, usize) -> i32>;
pub type ClipCountFn = Option<unsafe extern "C" fn() -> i32>;
pub type ClipClearFn = Option<unsafe extern "C" fn()>;
pub type ImeRequestFn = Option<unsafe extern "C" fn(u32, *const c_char) -> i32>;
pub type ImePollFn = Option<unsafe extern "C" fn(*mut c_char, usize) -> i32>;
pub type ImeCancelFn = Option<unsafe extern "C" fn()>;
pub type FontScalePercentFn = Option<unsafe extern "C" fn() -> i32>;
pub type NetResolveFn =
    Option<unsafe extern "C" fn(*const c_char, *mut c_char, usize) -> i32>;
pub type NetOpenFn = Option<unsafe extern "C" fn(i32, *const c_char, u16) -> i32>;
pub type NetStateFn = Option<unsafe extern "C" fn(i32) -> i32>;
pub type NetSendFn = Option<unsafe extern "C" fn(i32, *const c_void, usize) -> i32>;
pub type NetRecvFn = Option<unsafe extern "C" fn(i32, *mut c_void, usize) -> i32>;
pub type NetCloseFn = Option<unsafe extern "C" fn(i32) -> i32>;
pub type AudioOpenFn = Option<unsafe extern "C" fn(u32, u32, u32) -> i32>;
pub type AudioWriteFn =
    Option<unsafe extern "C" fn(i32, *const c_void, usize) -> i32>;
pub type AudioReadFn = Option<unsafe extern "C" fn(i32, *mut c_void, usize) -> i32>;
pub type AudioCloseFn = Option<unsafe extern "C" fn(i32) -> i32>;
pub type AudioSetVolumeFn = Option<unsafe extern "C" fn(u32) -> i32>;
pub type AudioGetVolumeFn = Option<unsafe extern "C" fn() -> i32>;
pub type AudioSetRouteFn = Option<unsafe extern "C" fn(u32) -> i32>;
pub type AudioStatusFn =
    Option<unsafe extern "C" fn(*mut c_char, usize) -> i32>;
pub type GpuInfoFn = Option<unsafe extern "C" fn(*mut GpuInfo) -> i32>;
pub type GpuFillTestFn =
    Option<unsafe extern "C" fn(u32, u32, *mut u32) -> i32>;
pub type HttpStartFn = Option<
    unsafe extern "C" fn(i32, *const c_char, *const c_char, *const c_void, usize) -> i32,
>;
pub type HttpPollFn = Option<unsafe extern "C" fn(i32) -> i32>;
pub type HttpStatusFn = Option<unsafe extern "C" fn(i32) -> i32>;
pub type HttpHeaderFn = Option<
    unsafe extern "C" fn(i32, *const c_char, *mut c_char, usize) -> i32,
>;
pub type HttpReadFn = Option<unsafe extern "C" fn(i32, *mut c_void, usize) -> i32>;
pub type HttpCloseFn = Option<unsafe extern "C" fn(i32) -> i32>;
pub type GrpcCallFn = Option<
    unsafe extern "C" fn(
        *const c_char,
        *const c_void,
        usize,
        *const c_char,
        *mut c_void,
        usize,
    ) -> i32,
>;
pub type GrpcPollFn = Option<unsafe extern "C" fn(i32) -> i32>;
pub type GrpcStatusFn = Option<unsafe extern "C" fn(i32) -> i32>;
pub type GrpcMessageFn = Option<
    unsafe extern "C" fn(i32, *mut c_char, usize) -> i32,
>;
pub type GrpcCloseFn = Option<unsafe extern "C" fn(i32) -> i32>;
pub type BtInfoFn = Option<unsafe extern "C" fn(*mut c_char, usize) -> i32>;
pub type BtScanStartFn = Option<unsafe extern "C" fn(*const c_char) -> i32>;
pub type BtScanPollFn =
    Option<unsafe extern "C" fn(i32, *mut c_char, usize) -> i32>;
pub type BtScanStopFn = Option<unsafe extern "C" fn(i32) -> i32>;
pub type BtOpenFn = Option<unsafe extern "C" fn(*const c_char, u16) -> i32>;
pub type BtStateFn = Option<unsafe extern "C" fn(i32) -> i32>;
pub type BtSendFn = Option<unsafe extern "C" fn(i32, *const c_void, usize) -> i32>;
pub type BtRecvFn = Option<unsafe extern "C" fn(i32, *mut c_void, usize) -> i32>;
pub type BtCloseFn = Option<unsafe extern "C" fn(i32) -> i32>;

/// GPU description (ABI v12). `size` is filled by the caller with
/// `size_of::<GpuInfo>()`.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct GpuInfo {
    pub size: u32,
    pub vendor_id: u32,
    pub device_id: u32,
    pub api_version: u32,
    pub driver_version: u32,
    pub device_name: [c_char; 64],
    pub driver_name: [c_char; 64],
}

impl Default for GpuInfo {
    fn default() -> Self {
        GpuInfo {
            size: core::mem::size_of::<GpuInfo>() as u32,
            vendor_id: 0,
            device_id: 0,
            api_version: 0,
            driver_version: 0,
            device_name: [0; 64],
            driver_name: [0; 64],
        }
    }
}

/// Overlay metadata (ABI v10). The OS owns the pixels; the app only sends
/// this description. `progress` is 0..=1000 or `OVERLAY_PROGRESS_INDETERMINATE`.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct OverlayInfo {
    pub size: u32,
    pub id: u32,
    pub progress: u32,
    pub flags: u32,
    pub state: u8,
    pub title: [c_char; 64],
    pub detail: [c_char; 96],
}

pub const OVERLAY_TITLE_MAX: usize = 64;
pub const OVERLAY_DETAIL_MAX: usize = 96;
pub const OVERLAY_PROGRESS_INDETERMINATE: u32 = 0xFFFF_FFFF;
pub const OVERLAY_CANCELLABLE: u32 = 1;
pub const OVERLAY_TRANSIENT: u32 = 2;
pub const OVERLAY_STICKY: u32 = 4;
pub const OVERLAY_RUNNING: u8 = 0;
pub const OVERLAY_DONE: u8 = 1;
pub const OVERLAY_FAILED: u8 = 2;
pub const OVERLAY_CANCELLED: u8 = 3;
pub const OVERLAY_ACTION_CANCEL: u32 = 1;
pub const OVERLAY_ACTION_OPEN: u32 = 2;
pub const OVERLAY_ACTION_DISMISS: u32 = 4;

impl OverlayInfo {
    pub fn new(title: &str, detail: &str, progress: u32, flags: u32) -> Self {
        let mut info = OverlayInfo {
            size: core::mem::size_of::<OverlayInfo>() as u32,
            id: 0,
            progress,
            flags,
            state: OVERLAY_RUNNING,
            title: [0; 64],
            detail: [0; 96],
        };
        for (dst, src) in info.title.iter_mut().zip(title.bytes()) {
            *dst = src as c_char;
        }
        for (dst, src) in info.detail.iter_mut().zip(detail.bytes()) {
            *dst = src as c_char;
        }
        info
    }
}

pub type OverlayShowFn =
    Option<unsafe extern "C" fn(*const OverlayInfo, *mut u32) -> i32>;
pub type OverlayUpdateFn =
    Option<unsafe extern "C" fn(u32, *const OverlayInfo) -> i32>;
pub type OverlayHideFn = Option<unsafe extern "C" fn(u32) -> i32>;
pub type OverlayPollFn = Option<unsafe extern "C" fn(u32, *mut u32) -> i32>;

#[repr(C)]
pub struct ApiV2Raw {
    pub size: u32,
    pub abi_version: u32,
    pub log_utf8: LogUtf8Fn,
    pub draw_text: DrawTextFn,
    pub request_permission: RequestPermissionFn,
    pub read_file: ReadFileFn,
    pub free: FreeFn,
}

#[repr(C)]
pub struct ApiV3Raw {
    pub size: u32,
    pub abi_version: u32,
    pub log_utf8: LogUtf8Fn,
    pub draw_text: DrawTextFn,
    pub request_permission: RequestPermissionFn,
    pub read_file: ReadFileFn,
    pub free: FreeFn,
    pub blit_pixels: BlitPixelsFn,
    pub read_file_part: ReadFilePartFn,
}

#[repr(C)]
pub struct ApiV4Raw {
    pub size: u32,
    pub abi_version: u32,
    pub log_utf8: LogUtf8Fn,
    pub draw_text: DrawTextFn,
    pub request_permission: RequestPermissionFn,
    pub read_file: ReadFileFn,
    pub free: FreeFn,
    pub blit_pixels: BlitPixelsFn,
    pub read_file_part: ReadFilePartFn,
    pub draw_text_weighted: DrawTextWeightedFn,
}

#[repr(C)]
pub struct ApiV5Raw {
    pub size: u32,
    pub abi_version: u32,
    pub log_utf8: LogUtf8Fn,
    pub draw_text: DrawTextFn,
    pub request_permission: RequestPermissionFn,
    pub read_file: ReadFileFn,
    pub free: FreeFn,
    pub blit_pixels: BlitPixelsFn,
    pub read_file_part: ReadFilePartFn,
    pub draw_text_weighted: DrawTextWeightedFn,
    pub layout_split_weighted: LayoutSplitWeightedFn,
}

#[repr(C)]
pub struct ApiV6Raw {
    pub size: u32,
    pub abi_version: u32,
    pub log_utf8: LogUtf8Fn,
    pub draw_text: DrawTextFn,
    pub request_permission: RequestPermissionFn,
    pub read_file: ReadFileFn,
    pub free: FreeFn,
    pub blit_pixels: BlitPixelsFn,
    pub read_file_part: ReadFilePartFn,
    pub draw_text_weighted: DrawTextWeightedFn,
    pub layout_split_weighted: LayoutSplitWeightedFn,
    pub measure_text: MeasureTextFn,
    pub draw_text_ex: DrawTextExFn,
    pub fill_rounded_rect: FillRoundedRectFn,
    pub draw_elevation: DrawElevationFn,
}

#[repr(C)]
pub struct ApiV7Raw {
    pub size: u32,
    pub abi_version: u32,
    pub log_utf8: LogUtf8Fn,
    pub draw_text: DrawTextFn,
    pub request_permission: RequestPermissionFn,
    pub read_file: ReadFileFn,
    pub free: FreeFn,
    pub blit_pixels: BlitPixelsFn,
    pub read_file_part: ReadFilePartFn,
    pub draw_text_weighted: DrawTextWeightedFn,
    pub layout_split_weighted: LayoutSplitWeightedFn,
    pub measure_text: MeasureTextFn,
    pub draw_text_ex: DrawTextExFn,
    pub fill_rounded_rect: FillRoundedRectFn,
    pub draw_elevation: DrawElevationFn,
    pub write_file: WriteFileFn,
    pub list_dir: ListDirFn,
    pub remove_file: RemoveFileFn,
    pub now_ms: NowMsFn,
}

#[repr(C)]
pub struct ApiV8Raw {
    pub size: u32,
    pub abi_version: u32,
    pub log_utf8: LogUtf8Fn,
    pub draw_text: DrawTextFn,
    pub request_permission: RequestPermissionFn,
    pub read_file: ReadFileFn,
    pub free: FreeFn,
    pub blit_pixels: BlitPixelsFn,
    pub read_file_part: ReadFilePartFn,
    pub draw_text_weighted: DrawTextWeightedFn,
    pub layout_split_weighted: LayoutSplitWeightedFn,
    pub measure_text: MeasureTextFn,
    pub draw_text_ex: DrawTextExFn,
    pub fill_rounded_rect: FillRoundedRectFn,
    pub draw_elevation: DrawElevationFn,
    pub write_file: WriteFileFn,
    pub list_dir: ListDirFn,
    pub remove_file: RemoveFileFn,
    pub now_ms: NowMsFn,
    pub clip_set_text: ClipSetTextFn,
    pub clip_set_uri: ClipSetUriFn,
    pub clip_set_file: ClipSetFileFn,
    pub clip_peek: ClipPeekFn,
    pub clip_count: ClipCountFn,
    pub clip_clear: ClipClearFn,
    pub ime_request: ImeRequestFn,
    pub ime_poll: ImePollFn,
    pub ime_cancel: ImeCancelFn,
    pub font_scale_percent: FontScalePercentFn,
}

#[repr(C)]
pub struct ApiV9Raw {
    pub size: u32,
    pub abi_version: u32,
    pub log_utf8: LogUtf8Fn,
    pub draw_text: DrawTextFn,
    pub request_permission: RequestPermissionFn,
    pub read_file: ReadFileFn,
    pub free: FreeFn,
    pub blit_pixels: BlitPixelsFn,
    pub read_file_part: ReadFilePartFn,
    pub draw_text_weighted: DrawTextWeightedFn,
    pub layout_split_weighted: LayoutSplitWeightedFn,
    pub measure_text: MeasureTextFn,
    pub draw_text_ex: DrawTextExFn,
    pub fill_rounded_rect: FillRoundedRectFn,
    pub draw_elevation: DrawElevationFn,
    pub write_file: WriteFileFn,
    pub list_dir: ListDirFn,
    pub remove_file: RemoveFileFn,
    pub now_ms: NowMsFn,
    pub clip_set_text: ClipSetTextFn,
    pub clip_set_uri: ClipSetUriFn,
    pub clip_set_file: ClipSetFileFn,
    pub clip_peek: ClipPeekFn,
    pub clip_count: ClipCountFn,
    pub clip_clear: ClipClearFn,
    pub ime_request: ImeRequestFn,
    pub ime_poll: ImePollFn,
    pub ime_cancel: ImeCancelFn,
    pub font_scale_percent: FontScalePercentFn,
    pub net_resolve: NetResolveFn,
    pub net_open: NetOpenFn,
    pub net_state: NetStateFn,
    pub net_send: NetSendFn,
    pub net_recv: NetRecvFn,
    pub net_close: NetCloseFn,
}

#[repr(C)]
pub struct ApiV10Raw {
    pub size: u32,
    pub abi_version: u32,
    pub log_utf8: LogUtf8Fn,
    pub draw_text: DrawTextFn,
    pub request_permission: RequestPermissionFn,
    pub read_file: ReadFileFn,
    pub free: FreeFn,
    pub blit_pixels: BlitPixelsFn,
    pub read_file_part: ReadFilePartFn,
    pub draw_text_weighted: DrawTextWeightedFn,
    pub layout_split_weighted: LayoutSplitWeightedFn,
    pub measure_text: MeasureTextFn,
    pub draw_text_ex: DrawTextExFn,
    pub fill_rounded_rect: FillRoundedRectFn,
    pub draw_elevation: DrawElevationFn,
    pub write_file: WriteFileFn,
    pub list_dir: ListDirFn,
    pub remove_file: RemoveFileFn,
    pub now_ms: NowMsFn,
    pub clip_set_text: ClipSetTextFn,
    pub clip_set_uri: ClipSetUriFn,
    pub clip_set_file: ClipSetFileFn,
    pub clip_peek: ClipPeekFn,
    pub clip_count: ClipCountFn,
    pub clip_clear: ClipClearFn,
    pub ime_request: ImeRequestFn,
    pub ime_poll: ImePollFn,
    pub ime_cancel: ImeCancelFn,
    pub font_scale_percent: FontScalePercentFn,
    pub net_resolve: NetResolveFn,
    pub net_open: NetOpenFn,
    pub net_state: NetStateFn,
    pub net_send: NetSendFn,
    pub net_recv: NetRecvFn,
    pub net_close: NetCloseFn,
    pub overlay_show: OverlayShowFn,
    pub overlay_update: OverlayUpdateFn,
    pub overlay_hide: OverlayHideFn,
    pub overlay_poll: OverlayPollFn,
}

#[repr(C)]
pub struct ApiV11Raw {
    pub size: u32,
    pub abi_version: u32,
    pub log_utf8: LogUtf8Fn,
    pub draw_text: DrawTextFn,
    pub request_permission: RequestPermissionFn,
    pub read_file: ReadFileFn,
    pub free: FreeFn,
    pub blit_pixels: BlitPixelsFn,
    pub read_file_part: ReadFilePartFn,
    pub draw_text_weighted: DrawTextWeightedFn,
    pub layout_split_weighted: LayoutSplitWeightedFn,
    pub measure_text: MeasureTextFn,
    pub draw_text_ex: DrawTextExFn,
    pub fill_rounded_rect: FillRoundedRectFn,
    pub draw_elevation: DrawElevationFn,
    pub write_file: WriteFileFn,
    pub list_dir: ListDirFn,
    pub remove_file: RemoveFileFn,
    pub now_ms: NowMsFn,
    pub clip_set_text: ClipSetTextFn,
    pub clip_set_uri: ClipSetUriFn,
    pub clip_set_file: ClipSetFileFn,
    pub clip_peek: ClipPeekFn,
    pub clip_count: ClipCountFn,
    pub clip_clear: ClipClearFn,
    pub ime_request: ImeRequestFn,
    pub ime_poll: ImePollFn,
    pub ime_cancel: ImeCancelFn,
    pub font_scale_percent: FontScalePercentFn,
    pub net_resolve: NetResolveFn,
    pub net_open: NetOpenFn,
    pub net_state: NetStateFn,
    pub net_send: NetSendFn,
    pub net_recv: NetRecvFn,
    pub net_close: NetCloseFn,
    pub overlay_show: OverlayShowFn,
    pub overlay_update: OverlayUpdateFn,
    pub overlay_hide: OverlayHideFn,
    pub overlay_poll: OverlayPollFn,
    pub audio_open: AudioOpenFn,
    pub audio_write: AudioWriteFn,
    pub audio_read: AudioReadFn,
    pub audio_close: AudioCloseFn,
    pub audio_set_volume: AudioSetVolumeFn,
    pub audio_get_volume: AudioGetVolumeFn,
    pub audio_set_route: AudioSetRouteFn,
    pub audio_status: AudioStatusFn,
}

#[repr(C)]
pub struct ApiV12Raw {
    pub size: u32,
    pub abi_version: u32,
    pub log_utf8: LogUtf8Fn,
    pub draw_text: DrawTextFn,
    pub request_permission: RequestPermissionFn,
    pub read_file: ReadFileFn,
    pub free: FreeFn,
    pub blit_pixels: BlitPixelsFn,
    pub read_file_part: ReadFilePartFn,
    pub draw_text_weighted: DrawTextWeightedFn,
    pub layout_split_weighted: LayoutSplitWeightedFn,
    pub measure_text: MeasureTextFn,
    pub draw_text_ex: DrawTextExFn,
    pub fill_rounded_rect: FillRoundedRectFn,
    pub draw_elevation: DrawElevationFn,
    pub write_file: WriteFileFn,
    pub list_dir: ListDirFn,
    pub remove_file: RemoveFileFn,
    pub now_ms: NowMsFn,
    pub clip_set_text: ClipSetTextFn,
    pub clip_set_uri: ClipSetUriFn,
    pub clip_set_file: ClipSetFileFn,
    pub clip_peek: ClipPeekFn,
    pub clip_count: ClipCountFn,
    pub clip_clear: ClipClearFn,
    pub ime_request: ImeRequestFn,
    pub ime_poll: ImePollFn,
    pub ime_cancel: ImeCancelFn,
    pub font_scale_percent: FontScalePercentFn,
    pub net_resolve: NetResolveFn,
    pub net_open: NetOpenFn,
    pub net_state: NetStateFn,
    pub net_send: NetSendFn,
    pub net_recv: NetRecvFn,
    pub net_close: NetCloseFn,
    pub overlay_show: OverlayShowFn,
    pub overlay_update: OverlayUpdateFn,
    pub overlay_hide: OverlayHideFn,
    pub overlay_poll: OverlayPollFn,
    pub audio_open: AudioOpenFn,
    pub audio_write: AudioWriteFn,
    pub audio_read: AudioReadFn,
    pub audio_close: AudioCloseFn,
    pub audio_set_volume: AudioSetVolumeFn,
    pub audio_get_volume: AudioGetVolumeFn,
    pub audio_set_route: AudioSetRouteFn,
    pub audio_status: AudioStatusFn,
    pub gpu_info: GpuInfoFn,
    pub gpu_fill_test: GpuFillTestFn,
}

#[repr(C)]
pub struct ApiV13Raw {
    pub size: u32,
    pub abi_version: u32,
    pub log_utf8: LogUtf8Fn,
    pub draw_text: DrawTextFn,
    pub request_permission: RequestPermissionFn,
    pub read_file: ReadFileFn,
    pub free: FreeFn,
    pub blit_pixels: BlitPixelsFn,
    pub read_file_part: ReadFilePartFn,
    pub draw_text_weighted: DrawTextWeightedFn,
    pub layout_split_weighted: LayoutSplitWeightedFn,
    pub measure_text: MeasureTextFn,
    pub draw_text_ex: DrawTextExFn,
    pub fill_rounded_rect: FillRoundedRectFn,
    pub draw_elevation: DrawElevationFn,
    pub write_file: WriteFileFn,
    pub list_dir: ListDirFn,
    pub remove_file: RemoveFileFn,
    pub now_ms: NowMsFn,
    pub clip_set_text: ClipSetTextFn,
    pub clip_set_uri: ClipSetUriFn,
    pub clip_set_file: ClipSetFileFn,
    pub clip_peek: ClipPeekFn,
    pub clip_count: ClipCountFn,
    pub clip_clear: ClipClearFn,
    pub ime_request: ImeRequestFn,
    pub ime_poll: ImePollFn,
    pub ime_cancel: ImeCancelFn,
    pub font_scale_percent: FontScalePercentFn,
    pub net_resolve: NetResolveFn,
    pub net_open: NetOpenFn,
    pub net_state: NetStateFn,
    pub net_send: NetSendFn,
    pub net_recv: NetRecvFn,
    pub net_close: NetCloseFn,
    pub overlay_show: OverlayShowFn,
    pub overlay_update: OverlayUpdateFn,
    pub overlay_hide: OverlayHideFn,
    pub overlay_poll: OverlayPollFn,
    pub audio_open: AudioOpenFn,
    pub audio_write: AudioWriteFn,
    pub audio_read: AudioReadFn,
    pub audio_close: AudioCloseFn,
    pub audio_set_volume: AudioSetVolumeFn,
    pub audio_get_volume: AudioGetVolumeFn,
    pub audio_set_route: AudioSetRouteFn,
    pub audio_status: AudioStatusFn,
    pub gpu_info: GpuInfoFn,
    pub gpu_fill_test: GpuFillTestFn,
    pub http_start: HttpStartFn,
    pub http_poll: HttpPollFn,
    pub http_status: HttpStatusFn,
    pub http_header: HttpHeaderFn,
    pub http_read: HttpReadFn,
    pub http_close: HttpCloseFn,
    pub grpc_call: GrpcCallFn,
    pub grpc_poll: GrpcPollFn,
    pub grpc_status: GrpcStatusFn,
    pub grpc_message: GrpcMessageFn,
    pub grpc_close: GrpcCloseFn,
}

#[repr(C)]
pub struct ApiV14Raw {
    pub size: u32,
    pub abi_version: u32,
    pub log_utf8: LogUtf8Fn,
    pub draw_text: DrawTextFn,
    pub request_permission: RequestPermissionFn,
    pub read_file: ReadFileFn,
    pub free: FreeFn,
    pub blit_pixels: BlitPixelsFn,
    pub read_file_part: ReadFilePartFn,
    pub draw_text_weighted: DrawTextWeightedFn,
    pub layout_split_weighted: LayoutSplitWeightedFn,
    pub measure_text: MeasureTextFn,
    pub draw_text_ex: DrawTextExFn,
    pub fill_rounded_rect: FillRoundedRectFn,
    pub draw_elevation: DrawElevationFn,
    pub write_file: WriteFileFn,
    pub list_dir: ListDirFn,
    pub remove_file: RemoveFileFn,
    pub now_ms: NowMsFn,
    pub clip_set_text: ClipSetTextFn,
    pub clip_set_uri: ClipSetUriFn,
    pub clip_set_file: ClipSetFileFn,
    pub clip_peek: ClipPeekFn,
    pub clip_count: ClipCountFn,
    pub clip_clear: ClipClearFn,
    pub ime_request: ImeRequestFn,
    pub ime_poll: ImePollFn,
    pub ime_cancel: ImeCancelFn,
    pub font_scale_percent: FontScalePercentFn,
    pub net_resolve: NetResolveFn,
    pub net_open: NetOpenFn,
    pub net_state: NetStateFn,
    pub net_send: NetSendFn,
    pub net_recv: NetRecvFn,
    pub net_close: NetCloseFn,
    pub overlay_show: OverlayShowFn,
    pub overlay_update: OverlayUpdateFn,
    pub overlay_hide: OverlayHideFn,
    pub overlay_poll: OverlayPollFn,
    pub audio_open: AudioOpenFn,
    pub audio_write: AudioWriteFn,
    pub audio_read: AudioReadFn,
    pub audio_close: AudioCloseFn,
    pub audio_set_volume: AudioSetVolumeFn,
    pub audio_get_volume: AudioGetVolumeFn,
    pub audio_set_route: AudioSetRouteFn,
    pub audio_status: AudioStatusFn,
    pub gpu_info: GpuInfoFn,
    pub gpu_fill_test: GpuFillTestFn,
    pub http_start: HttpStartFn,
    pub http_poll: HttpPollFn,
    pub http_status: HttpStatusFn,
    pub http_header: HttpHeaderFn,
    pub http_read: HttpReadFn,
    pub http_close: HttpCloseFn,
    pub grpc_call: GrpcCallFn,
    pub grpc_poll: GrpcPollFn,
    pub grpc_status: GrpcStatusFn,
    pub grpc_message: GrpcMessageFn,
    pub grpc_close: GrpcCloseFn,
    pub bt_info: BtInfoFn,
    pub bt_scan_start: BtScanStartFn,
    pub bt_scan_poll: BtScanPollFn,
    pub bt_scan_stop: BtScanStopFn,
    pub bt_open: BtOpenFn,
    pub bt_state: BtStateFn,
    pub bt_send: BtSendFn,
    pub bt_recv: BtRecvFn,
    pub bt_close: BtCloseFn,
}

#[derive(Clone, Copy)]
pub struct ApiV2 {
    raw: *const ApiV2Raw,
}

#[derive(Clone, Copy)]
pub struct ApiV3 {
    raw: *const ApiV3Raw,
}

#[derive(Clone, Copy)]
pub struct ApiV4 {
    raw: *const ApiV4Raw,
}

#[derive(Clone, Copy)]
pub struct ApiV5 {
    raw: *const ApiV5Raw,
}

#[derive(Clone, Copy)]
pub struct ApiV6 {
    raw: *const ApiV6Raw,
}

#[derive(Clone, Copy)]
pub struct ApiV7 {
    raw: *const ApiV7Raw,
}

#[derive(Clone, Copy)]
pub struct ApiV8 {
    raw: *const ApiV8Raw,
}

#[derive(Clone, Copy)]
pub struct ApiV9 {
    raw: *const ApiV9Raw,
}

#[derive(Clone, Copy)]
pub struct ApiV10 {
    raw: *const ApiV10Raw,
}

#[derive(Clone, Copy)]
pub struct ApiV11 {
    raw: *const ApiV11Raw,
}

#[derive(Clone, Copy)]
pub struct ApiV12 {
    raw: *const ApiV12Raw,
}

#[derive(Clone, Copy)]
pub struct ApiV13 {
    raw: *const ApiV13Raw,
}

#[derive(Clone, Copy)]
pub struct ApiV14 {
    raw: *const ApiV14Raw,
}

const _: [(); 1] = [(); (core::mem::size_of::<ApiV2Raw>() == 48) as usize];
const _: [(); 1] = [(); (core::mem::size_of::<ApiV3Raw>() == 64) as usize];
const _: [(); 1] = [(); (core::mem::size_of::<ApiV4Raw>() == 72) as usize];
const _: [(); 1] = [(); (core::mem::size_of::<ApiV5Raw>() == 80) as usize];
const _: [(); 1] = [(); (core::mem::size_of::<ApiV6Raw>() == 112) as usize];
const _: [(); 1] = [(); (core::mem::size_of::<ApiV7Raw>() == 144) as usize];
const _: [(); 1] = [(); (core::mem::size_of::<ApiV8Raw>() == 224) as usize];
const _: [(); 1] = [(); (core::mem::size_of::<ApiV9Raw>() == 272) as usize];
const _: [(); 1] = [(); (core::mem::size_of::<ApiV10Raw>() == 304) as usize];
const _: [(); 1] = [(); (core::mem::size_of::<ApiV11Raw>() == 368) as usize];
const _: [(); 1] = [(); (core::mem::size_of::<ApiV12Raw>() == 384) as usize];
const _: [(); 1] = [(); (core::mem::size_of::<ApiV13Raw>() == 472) as usize];
const _: [(); 1] = [(); (core::mem::size_of::<ApiV14Raw>() == 544) as usize];
const _: [(); 1] = [(); (core::mem::size_of::<GpuInfo>() == 148) as usize];

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Rect {
    pub x: i32,
    pub y: i32,
    pub w: i32,
    pub h: i32,
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct TextMetrics {
    pub width: i32,
    pub height: i32,
    pub advance: i32,
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct InputEvent {
    pub kind: u32,
    pub code: u32,
    pub x: i32,
    pub y: i32,
    pub pressed: u32,
}

const _: [(); 1] = [(); (core::mem::size_of::<Rect>() == 16) as usize];
const _: [(); 1] = [(); (core::mem::size_of::<InputEvent>() == 20) as usize];

pub const PERM_UI_DISPLAY: u32 = 1 << 0;
pub const PERM_STORAGE_READ: u32 = 1 << 1;
pub const PERM_STORAGE_WRITE_APP: u32 = 1 << 2;
pub const PERM_INPUT_RECEIVE: u32 = 1 << 3;
pub const PERM_MEDIA_READ: u32 = 1 << 4;
pub const PERM_NET_INTERNET: u32 = 1 << 5;
pub const PERM_UI_OVERLAY: u32 = 1 << 6;
pub const PERM_AUDIO_PLAYBACK: u32 = 1 << 7;
pub const PERM_AUDIO_CAPTURE: u32 = 1 << 8;
pub const PERM_GPU_USE: u32 = 1 << 9;
pub const PERM_BT_USE: u32 = 1 << 10;

pub const NET_TCP: i32 = 1;
pub const NET_UDP: i32 = 2;
pub const NET_CLOSED: i32 = 0;
pub const NET_CONNECTING: i32 = 1;
pub const NET_OPEN: i32 = 2;
pub const NET_ERR_GENERIC: i32 = -1;
pub const NET_ERR_PERM: i32 = -2;
pub const NET_ERR_ARG: i32 = -3;
pub const NET_ERR_LIMIT: i32 = -4;
pub const NET_ERR_RESOLVE: i32 = -5;
pub const NET_ERR_TIMEOUT: i32 = -6;
pub const NET_ERR_REFUSED: i32 = -7;
pub const NET_ERR_UNREACH: i32 = -8;
pub const NET_ERR_AGAIN: i32 = -9;
pub const NET_ERR_STATE: i32 = -10;
pub const NET_ERR_CLOSED: i32 = -11;

pub const HTTP_SVC_GET: i32 = 1;
pub const HTTP_SVC_POST: i32 = 2;
pub const HTTP_SVC_PUT: i32 = 3;
pub const HTTP_SVC_DELETE: i32 = 4;
pub const HTTP_SVC_PATCH: i32 = 5;
pub const HTTP_SVC_HEAD: i32 = 6;
pub const HTTP_SVC_OPTIONS: i32 = 7;
pub const HTTP_SVC_ERR_GENERIC: i32 = -1;
pub const HTTP_SVC_ERR_PERM: i32 = -2;
pub const HTTP_SVC_ERR_ARG: i32 = -3;
pub const HTTP_SVC_ERR_LIMIT: i32 = -4;
pub const HTTP_SVC_ERR_AGAIN: i32 = -5;
pub const HTTP_SVC_ERR_STATE: i32 = -6;
pub const HTTP_SVC_ERR_NET: i32 = -7;
pub const HTTP_SVC_ERR_TLS: i32 = -8;
pub const HTTP_SVC_ERR_HTTP: i32 = -9;
pub const HTTP_SVC_ERR_TOO_LARGE: i32 = -10;

pub const GRPC_ERR_GENERIC: i32 = -1;
pub const GRPC_ERR_PERM: i32 = -2;
pub const GRPC_ERR_ARG: i32 = -3;
pub const GRPC_ERR_LIMIT: i32 = -4;
pub const GRPC_ERR_AGAIN: i32 = -5;
pub const GRPC_ERR_STATE: i32 = -6;
pub const GRPC_ERR_NET: i32 = -7;
pub const GRPC_ERR_TLS: i32 = -8;
pub const GRPC_ERR_PROTO: i32 = -9;
pub const GRPC_ERR_TOO_LARGE: i32 = -10;

pub const BT_CONNECTING: i32 = 0;
pub const BT_OPEN: i32 = 1;
pub const BT_ERR_GENERIC: i32 = -1;
pub const BT_ERR_PERM: i32 = -2;
pub const BT_ERR_ARG: i32 = -3;
pub const BT_ERR_LIMIT: i32 = -4;
pub const BT_ERR_AGAIN: i32 = -5;
pub const BT_ERR_STATE: i32 = -6;
pub const BT_ERR_NOT_FOUND: i32 = -7;
pub const BT_ERR_UNAVAILABLE: i32 = -8;
pub const BT_ERR_REFUSED: i32 = -9;
pub const BT_ERR_CLOSED: i32 = -10;
pub const BT_ERR_DONE: i32 = -11;

pub const INPUT_KEY: u32 = 1;
pub const INPUT_TOUCH: u32 = 2;
pub const TEXT_WEIGHT_REGULAR: u32 = 0;
pub const TEXT_WEIGHT_BOLD: u32 = 1;
pub const LAYOUT_AXIS_HORIZONTAL: u32 = 0;
pub const LAYOUT_AXIS_VERTICAL: u32 = 1;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ApiError {
    InvalidTable,
    Unsupported,
    Unavailable,
    InvalidArgument,
    InvalidText,
    TooLong,
    Runtime(i32),
}

#[cfg(not(qeapp_combined_crate))]
impl fmt::Display for ApiError {
    fn fmt(&self, formatter: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            Self::InvalidTable => formatter.write_str("invalid framework API table"),
            Self::Unsupported => formatter.write_str("framework API revision is unsupported"),
            Self::Unavailable => formatter.write_str("framework callback is unavailable"),
            Self::InvalidArgument => formatter.write_str("invalid API argument"),
            Self::InvalidText => formatter.write_str("text must be UTF-8 without NUL"),
            Self::TooLong => formatter.write_str("text exceeds the fixed buffer"),
            Self::Runtime(code) => write!(formatter, "framework API returned {code}"),
        }
    }
}

pub type Result<T> = core::result::Result<T, ApiError>;

pub struct NulString<const N: usize> {
    bytes: core::mem::MaybeUninit<[u8; N]>,
    len: usize,
}

impl<const N: usize> NulString<N> {
    pub fn new() -> Self {
        let mut text = Self {
            bytes: core::mem::MaybeUninit::uninit(),
            len: 0,
        };
        unsafe { text.bytes.as_mut_ptr().cast::<u8>().write(0) };
        text
    }

    pub fn write(&mut self, value: &[u8]) -> Result<()> {
        if N == 0 || value.len() >= N {
            return Err(ApiError::TooLong);
        }
        if !valid_utf8_without_nul(value) {
            return Err(ApiError::InvalidText);
        }
        unsafe {
            let output = self.bytes.as_mut_ptr().cast::<u8>();
            for (index, byte) in value.iter().enumerate() {
                output.add(index).write(*byte);
            }
            output.add(value.len()).write(0);
        }
        self.len = value.len();
        Ok(())
    }

    pub fn as_bytes(&self) -> &[u8] {
        unsafe { core::slice::from_raw_parts(self.bytes.as_ptr().cast::<u8>(), self.len) }
    }

    pub fn as_cstr(&self) -> &CStr {
        unsafe { CStr::from_ptr(self.bytes.as_ptr().cast::<c_char>()) }
    }
}

fn valid_utf8_without_nul(value: &[u8]) -> bool {
    let mut bytes = value.iter();
    while let Some(&first) = bytes.next() {
        match first {
            0 => return false,
            0x01..=0x7f => {}
            0xc2..=0xdf => {
                if !continuation(bytes.next()) {
                    return false;
                }
            }
            0xe0..=0xef => {
                let Some(&second) = bytes.next() else {
                    return false;
                };
                if (first == 0xe0 && !(0xa0..=0xbf).contains(&second))
                    || (first == 0xed && !(0x80..=0x9f).contains(&second))
                    || !continuation(bytes.next())
                {
                    return false;
                }
            }
            0xf0..=0xf4 => {
                let Some(&second) = bytes.next() else {
                    return false;
                };
                if (first == 0xf0 && !(0x90..=0xbf).contains(&second))
                    || (first == 0xf4 && !(0x80..=0x8f).contains(&second))
                    || !continuation(bytes.next())
                    || !continuation(bytes.next())
                {
                    return false;
                }
            }
            _ => return false,
        }
    }
    true
}

fn continuation(value: Option<&u8>) -> bool {
    value.map_or(false, |byte| (0x80..=0xbf).contains(byte))
}

pub fn permission_bit(name: &str) -> u32 {
    if name == "ui.display" {
        PERM_UI_DISPLAY
    } else if name == "storage.read" {
        PERM_STORAGE_READ
    } else if name == "storage.write.app" {
        PERM_STORAGE_WRITE_APP
    } else if name == "input.receive" {
        PERM_INPUT_RECEIVE
    } else if name == "media.read" {
        PERM_MEDIA_READ
    } else if name == "net.internet" {
        PERM_NET_INTERNET
    } else if name == "ui.overlay" {
        PERM_UI_OVERLAY
    } else if name == "audio.playback" {
        PERM_AUDIO_PLAYBACK
    } else if name == "audio.capture" {
        PERM_AUDIO_CAPTURE
    } else if name == "gpu.use" {
        PERM_GPU_USE
    } else if name == "bt.use" {
        PERM_BT_USE
    } else {
        0
    }
}

pub struct FileBuffer {
    data: *mut c_void,
    len: usize,
    free: FreeFn,
}

impl FileBuffer {
    fn new(data: *mut c_void, len: usize, free: FreeFn) -> Self {
        Self { data, len, free }
    }

    pub fn as_slice(&self) -> &[u8] {
        if self.len == 0 {
            return &[];
        }
        unsafe { core::slice::from_raw_parts(self.data.cast::<u8>(), self.len) }
    }

    pub fn len(&self) -> usize {
        self.len
    }

    pub fn is_empty(&self) -> bool {
        self.len == 0
    }
}

impl Drop for FileBuffer {
    fn drop(&mut self) {
        if !self.data.is_null() {
            if let Some(free) = self.free {
                unsafe { free(self.data) };
            }
        }
    }
}

pub trait ApiTable: Sized {
    const VERSION: u32;

    unsafe fn from_raw(raw: *const Self) -> Result<Self>;
}

macro_rules! impl_api_deref {
    ($wrapper:ident, $raw:ty) => {
        impl core::ops::Deref for $wrapper {
            type Target = $raw;

            fn deref(&self) -> &Self::Target {
                unsafe { &*self.raw }
            }
        }
    };
}

impl_api_deref!(ApiV2, ApiV2Raw);
impl_api_deref!(ApiV3, ApiV3Raw);
impl_api_deref!(ApiV4, ApiV4Raw);
impl_api_deref!(ApiV5, ApiV5Raw);
impl_api_deref!(ApiV6, ApiV6Raw);
impl_api_deref!(ApiV7, ApiV7Raw);
impl_api_deref!(ApiV8, ApiV8Raw);
impl_api_deref!(ApiV9, ApiV9Raw);
impl_api_deref!(ApiV10, ApiV10Raw);
impl_api_deref!(ApiV11, ApiV11Raw);
impl_api_deref!(ApiV12, ApiV12Raw);
impl_api_deref!(ApiV13, ApiV13Raw);
impl_api_deref!(ApiV14, ApiV14Raw);

macro_rules! impl_common_api {
    ($name:ident, $raw:ty, $version:expr) => {
        impl ApiTable for $name {
            const VERSION: u32 = $version;

            unsafe fn from_raw(raw: *const Self) -> Result<Self> {
                if raw.is_null() {
                    return Err(ApiError::InvalidTable);
                }
                let header = raw.cast::<ApiV2Raw>();
                let size = unsafe { ptr::read_unaligned(header.cast::<u32>()) };
                let abi_version = unsafe { ptr::read_unaligned(header.cast::<u32>().add(1)) };
                if size < core::mem::size_of::<$raw>() as u32 || abi_version != $version {
                    return Err(ApiError::InvalidTable);
                }
                Ok(Self {
                    raw: raw.cast::<$raw>(),
                })
            }
        }

        impl $name {
            pub fn version(&self) -> u32 {
                self.abi_version
            }

            pub unsafe fn log(&self, message: &str) -> Result<()> {
                let mut buffer = NulString::<512>::new();
                buffer.write(message.as_bytes())?;
                self.log_cstr(buffer.as_cstr())
            }

            pub unsafe fn log_cstr(&self, message: &CStr) -> Result<()> {
                let callback = self.log_utf8.ok_or(ApiError::Unavailable)?;
                callback(message.as_ptr() as *const c_char);
                Ok(())
            }

            pub unsafe fn draw_text(&self, x: i32, y: i32, text: &str) -> Result<()> {
                let mut buffer = NulString::<512>::new();
                buffer.write(text.as_bytes())?;
                self.draw_text_cstr(x, y, buffer.as_cstr())
            }

            pub unsafe fn draw_text_cstr(&self, x: i32, y: i32, text: &CStr) -> Result<()> {
                let callback = unsafe { (*self.raw).draw_text }.ok_or(ApiError::Unavailable)?;
                let status = callback(x, y, text.as_ptr() as *const c_char);
                if status == 0 {
                    Ok(())
                } else {
                    Err(ApiError::Runtime(status))
                }
            }

            pub unsafe fn request_permission(&self, permission: &str) -> Result<()> {
                let mut buffer = NulString::<64>::new();
                buffer.write(permission.as_bytes())?;
                self.request_permission_cstr(buffer.as_cstr())
            }

            pub unsafe fn request_permission_cstr(&self, permission: &CStr) -> Result<()> {
                let callback =
                    unsafe { (*self.raw).request_permission }.ok_or(ApiError::Unavailable)?;
                let status = callback(permission.as_ptr() as *const c_char);
                if status == 0 {
                    Ok(())
                } else {
                    Err(ApiError::Runtime(status))
                }
            }

            pub unsafe fn read_file(&self, path: &str) -> Result<FileBuffer> {
                let mut buffer = NulString::<512>::new();
                buffer.write(path.as_bytes())?;
                self.read_file_cstr(buffer.as_cstr())
            }

            pub unsafe fn read_file_cstr(&self, path: &CStr) -> Result<FileBuffer> {
                let callback = unsafe { (*self.raw).read_file }.ok_or(ApiError::Unavailable)?;
                let free = self.free.ok_or(ApiError::Unavailable)?;
                let mut data = ptr::null_mut::<c_void>();
                let mut len = 0usize;
                let status = callback(path.as_ptr() as *const c_char, &mut data, &mut len);
                if status != 0 {
                    if !data.is_null() {
                        free(data);
                    }
                    return Err(ApiError::Runtime(status));
                }
                Ok(FileBuffer::new(data, len, Some(free)))
            }
        }
    };
}

impl_common_api!(ApiV2, ApiV2Raw, 2);
impl_common_api!(ApiV3, ApiV3Raw, 3);
impl_common_api!(ApiV4, ApiV4Raw, 4);
impl_common_api!(ApiV5, ApiV5Raw, 5);
impl_common_api!(ApiV6, ApiV6Raw, 6);
impl_common_api!(ApiV7, ApiV7Raw, 7);
impl_common_api!(ApiV8, ApiV8Raw, 8);
impl_common_api!(ApiV9, ApiV9Raw, 9);
impl_common_api!(ApiV10, ApiV10Raw, 10);
impl_common_api!(ApiV11, ApiV11Raw, 11);
impl_common_api!(ApiV12, ApiV12Raw, 12);
impl_common_api!(ApiV13, ApiV13Raw, 13);
impl_common_api!(ApiV14, ApiV14Raw, 14);

impl ApiV7 {
    pub unsafe fn now_ms(&self) -> Result<u64> {
        let callback = self.now_ms.ok_or(ApiError::Unavailable)?;
        Ok(callback())
    }

    pub unsafe fn write_file(&self, path: &str, data: &[u8]) -> Result<usize> {
        let mut buffer = NulString::<512>::new();
        buffer.write(path.as_bytes())?;
        let callback = self.write_file.ok_or(ApiError::Unavailable)?;
        let status = callback(buffer.as_cstr().as_ptr() as *const c_char,
                              data.as_ptr().cast::<c_void>(), data.len());
        if status < 0 {
            Err(ApiError::Runtime(status))
        } else {
            Ok(status as usize)
        }
    }

    pub unsafe fn write_text(&self, path: &str, text: &str) -> Result<usize> {
        self.write_file(path, text.as_bytes())
    }

    pub unsafe fn list_dir(&self, path: &str, out: &mut [u8]) -> Result<usize> {
        let mut buffer = NulString::<512>::new();
        buffer.write(path.as_bytes())?;
        let callback = self.list_dir.ok_or(ApiError::Unavailable)?;
        let status = callback(buffer.as_cstr().as_ptr() as *const c_char,
                              out.as_mut_ptr().cast::<c_char>(), out.len() as u32);
        if status < 0 {
            Err(ApiError::Runtime(status))
        } else {
            Ok(status as usize)
        }
    }

    pub unsafe fn remove_file(&self, path: &str) -> Result<()> {
        let mut buffer = NulString::<512>::new();
        buffer.write(path.as_bytes())?;
        let callback = self.remove_file.ok_or(ApiError::Unavailable)?;
        let status = callback(buffer.as_cstr().as_ptr() as *const c_char);
        if status == 0 {
            Ok(())
        } else {
            Err(ApiError::Runtime(status))
        }
    }
}

macro_rules! impl_media_api {
    ($name:ident) => {
        impl $name {
            pub unsafe fn blit_pixels(
                &self,
                x: i32,
                y: i32,
                width: i32,
                height: i32,
                stride: i32,
                pixels: &[u16],
            ) -> Result<()> {
                let callback = unsafe { (*self.raw).blit_pixels }.ok_or(ApiError::Unavailable)?;
                let status = callback(x, y, width, height, stride, pixels.as_ptr());
                if status == 0 {
                    Ok(())
                } else {
                    Err(ApiError::Runtime(status))
                }
            }

            pub unsafe fn read_file_part(
                &self,
                path: &str,
                offset: u32,
                out: &mut [u8],
            ) -> Result<()> {
                let mut buffer = NulString::<512>::new();
                buffer.write(path.as_bytes())?;
                let callback =
                    unsafe { (*self.raw).read_file_part }.ok_or(ApiError::Unavailable)?;
                let status = callback(
                    buffer.as_cstr().as_ptr() as *const c_char,
                    offset,
                    out.len(),
                    out.as_mut_ptr().cast::<c_void>(),
                );
                if status == 0 {
                    Ok(())
                } else {
                    Err(ApiError::Runtime(status))
                }
            }
        }
    };
}

impl_media_api!(ApiV3);
impl_media_api!(ApiV4);
impl_media_api!(ApiV5);
impl_media_api!(ApiV6);
impl_media_api!(ApiV7);
impl_media_api!(ApiV8);
impl_media_api!(ApiV9);

impl ApiV4 {
    pub unsafe fn draw_text_weighted(&self, x: i32, y: i32, text: &str, weight: u32) -> Result<()> {
        let mut buffer = NulString::<512>::new();
        buffer.write(text.as_bytes())?;
        let callback = unsafe { (*self.raw).draw_text_weighted }.ok_or(ApiError::Unavailable)?;
        let status = callback(x, y, buffer.as_cstr().as_ptr() as *const c_char, weight);
        if status == 0 {
            Ok(())
        } else {
            Err(ApiError::Runtime(status))
        }
    }
}

impl ApiV5 {
    pub unsafe fn draw_text_weighted(&self, x: i32, y: i32, text: &str, weight: u32) -> Result<()> {
        let mut buffer = NulString::<512>::new();
        buffer.write(text.as_bytes())?;
        let callback = unsafe { (*self.raw).draw_text_weighted }.ok_or(ApiError::Unavailable)?;
        let status = callback(x, y, buffer.as_cstr().as_ptr() as *const c_char, weight);
        if status == 0 {
            Ok(())
        } else {
            Err(ApiError::Runtime(status))
        }
    }

    #[allow(clippy::too_many_arguments)]
    pub unsafe fn layout_split_weighted(
        &self,
        x: i32,
        y: i32,
        width: i32,
        height: i32,
        axis: u32,
        weights: &[u32],
        gap: u32,
        out: &mut [Rect],
    ) -> Result<()> {
        if weights.is_empty() || weights.len() != out.len() || weights.len() > u32::MAX as usize {
            return Err(ApiError::InvalidArgument);
        }
        let callback = unsafe { (*self.raw).layout_split_weighted }.ok_or(ApiError::Unavailable)?;
        let status = callback(
            x,
            y,
            width,
            height,
            axis,
            weights.as_ptr(),
            weights.len() as u32,
            gap,
            out.as_mut_ptr(),
        );
        if status == 0 {
            Ok(())
        } else {
            Err(ApiError::Runtime(status))
        }
    }
}

impl ApiV6 {
    pub unsafe fn draw_text_weighted(&self, x: i32, y: i32, text: &str, weight: u32) -> Result<()> {
        let mut buffer = NulString::<512>::new();
        buffer.write(text.as_bytes())?;
        let callback = unsafe { (*self.raw).draw_text_weighted }.ok_or(ApiError::Unavailable)?;
        let status = callback(x, y, buffer.as_cstr().as_ptr() as *const c_char, weight);
        if status == 0 {
            Ok(())
        } else {
            Err(ApiError::Runtime(status))
        }
    }

    #[allow(clippy::too_many_arguments)]
    pub unsafe fn layout_split_weighted(
        &self,
        x: i32,
        y: i32,
        width: i32,
        height: i32,
        axis: u32,
        weights: &[u32],
        gap: u32,
        out: &mut [Rect],
    ) -> Result<()> {
        if weights.is_empty() || weights.len() != out.len() || weights.len() > u32::MAX as usize {
            return Err(ApiError::InvalidArgument);
        }
        let callback = unsafe { (*self.raw).layout_split_weighted }.ok_or(ApiError::Unavailable)?;
        let status = callback(
            x,
            y,
            width,
            height,
            axis,
            weights.as_ptr(),
            weights.len() as u32,
            gap,
            out.as_mut_ptr(),
        );
        if status == 0 {
            Ok(())
        } else {
            Err(ApiError::Runtime(status))
        }
    }

    pub unsafe fn measure_text(&self, text: &str, size_px: u32) -> Result<TextMetrics> {
        let mut buffer = NulString::<512>::new();
        buffer.write(text.as_bytes())?;
        let callback = unsafe { (*self.raw).measure_text }.ok_or(ApiError::Unavailable)?;
        let mut metrics = TextMetrics::default();
        let status = callback(buffer.as_cstr().as_ptr() as *const c_char,
                              size_px, &mut metrics);
        if status == 0 {
            Ok(metrics)
        } else {
            Err(ApiError::Runtime(status))
        }
    }

    #[allow(clippy::too_many_arguments)]
    pub unsafe fn draw_text_ex(&self, x: i32, y: i32, text: &str, size_px: u32,
                               weight: u32, fg: u16, bg: u16) -> Result<()> {
        let mut buffer = NulString::<512>::new();
        buffer.write(text.as_bytes())?;
        let callback = unsafe { (*self.raw).draw_text_ex }.ok_or(ApiError::Unavailable)?;
        let status = callback(x, y, buffer.as_cstr().as_ptr() as *const c_char,
                              size_px, weight, fg, bg);
        if status == 0 {
            Ok(())
        } else {
            Err(ApiError::Runtime(status))
        }
    }

    pub unsafe fn fill_rounded_rect(&self, x: i32, y: i32, w: i32, h: i32,
                                    radius: i32, colour: u16) -> Result<()> {
        let callback = unsafe { (*self.raw).fill_rounded_rect }.ok_or(ApiError::Unavailable)?;
        let status = callback(x, y, w, h, radius, colour);
        if status == 0 {
            Ok(())
        } else {
            Err(ApiError::Runtime(status))
        }
    }

    pub unsafe fn draw_elevation(&self, x: i32, y: i32, w: i32, h: i32,
                                 radius: i32, level: u32) -> Result<()> {
        let callback = unsafe { (*self.raw).draw_elevation }.ok_or(ApiError::Unavailable)?;
        let status = callback(x, y, w, h, radius, level);
        if status == 0 {
            Ok(())
        } else {
            Err(ApiError::Runtime(status))
        }
    }
}

impl ApiV7 {
    pub unsafe fn draw_text_weighted(&self, x: i32, y: i32, text: &str, weight: u32) -> Result<()> {
        let mut buffer = NulString::<512>::new();
        buffer.write(text.as_bytes())?;
        let callback = unsafe { (*self.raw).draw_text_weighted }.ok_or(ApiError::Unavailable)?;
        let status = callback(x, y, buffer.as_cstr().as_ptr() as *const c_char, weight);
        if status == 0 {
            Ok(())
        } else {
            Err(ApiError::Runtime(status))
        }
    }

    #[allow(clippy::too_many_arguments)]
    pub unsafe fn layout_split_weighted(
        &self,
        x: i32,
        y: i32,
        width: i32,
        height: i32,
        axis: u32,
        weights: &[u32],
        gap: u32,
        out: &mut [Rect],
    ) -> Result<()> {
        if weights.is_empty() || weights.len() != out.len() || weights.len() > u32::MAX as usize {
            return Err(ApiError::InvalidArgument);
        }
        let callback = unsafe { (*self.raw).layout_split_weighted }.ok_or(ApiError::Unavailable)?;
        let status = callback(
            x,
            y,
            width,
            height,
            axis,
            weights.as_ptr(),
            weights.len() as u32,
            gap,
            out.as_mut_ptr(),
        );
        if status == 0 {
            Ok(())
        } else {
            Err(ApiError::Runtime(status))
        }
    }

    pub unsafe fn measure_text(&self, text: &str, size_px: u32) -> Result<TextMetrics> {
        let mut buffer = NulString::<512>::new();
        buffer.write(text.as_bytes())?;
        let callback = unsafe { (*self.raw).measure_text }.ok_or(ApiError::Unavailable)?;
        let mut metrics = TextMetrics::default();
        let status = callback(buffer.as_cstr().as_ptr() as *const c_char,
                              size_px, &mut metrics);
        if status == 0 {
            Ok(metrics)
        } else {
            Err(ApiError::Runtime(status))
        }
    }

    #[allow(clippy::too_many_arguments)]
    pub unsafe fn draw_text_ex(&self, x: i32, y: i32, text: &str, size_px: u32,
                               weight: u32, fg: u16, bg: u16) -> Result<()> {
        let mut buffer = NulString::<512>::new();
        buffer.write(text.as_bytes())?;
        let callback = unsafe { (*self.raw).draw_text_ex }.ok_or(ApiError::Unavailable)?;
        let status = callback(x, y, buffer.as_cstr().as_ptr() as *const c_char,
                              size_px, weight, fg, bg);
        if status == 0 {
            Ok(())
        } else {
            Err(ApiError::Runtime(status))
        }
    }

    pub unsafe fn fill_rounded_rect(&self, x: i32, y: i32, w: i32, h: i32,
                                    radius: i32, colour: u16) -> Result<()> {
        let callback = unsafe { (*self.raw).fill_rounded_rect }.ok_or(ApiError::Unavailable)?;
        let status = callback(x, y, w, h, radius, colour);
        if status == 0 {
            Ok(())
        } else {
            Err(ApiError::Runtime(status))
        }
    }

    pub unsafe fn draw_elevation(&self, x: i32, y: i32, w: i32, h: i32,
                                 radius: i32, level: u32) -> Result<()> {
        let callback = unsafe { (*self.raw).draw_elevation }.ok_or(ApiError::Unavailable)?;
        let status = callback(x, y, w, h, radius, level);
        if status == 0 {
            Ok(())
        } else {
            Err(ApiError::Runtime(status))
        }
    }
}

impl ApiV8 {
    fn as_v7(&self) -> ApiV7 {
        ApiV7 { raw: self.raw.cast::<ApiV7Raw>() }
    }

    pub unsafe fn clip_set_text(&self, text: &str) -> Result<()> {
        let mut value = NulString::<262_145>::new();
        value.write(text.as_bytes())?;
        let callback = self.clip_set_text.ok_or(ApiError::Unavailable)?;
        let status = callback(value.as_cstr().as_ptr());
        if status == 0 { Ok(()) } else { Err(ApiError::Runtime(status)) }
    }

    pub unsafe fn clip_set_uri(&self, uri: &str) -> Result<()> {
        let mut value = NulString::<4096>::new();
        value.write(uri.as_bytes())?;
        let callback = self.clip_set_uri.ok_or(ApiError::Unavailable)?;
        let status = callback(value.as_cstr().as_ptr());
        if status == 0 { Ok(()) } else { Err(ApiError::Runtime(status)) }
    }

    pub unsafe fn clip_set_file(&self, path: &str) -> Result<()> {
        let mut value = NulString::<4096>::new();
        value.write(path.as_bytes())?;
        let callback = self.clip_set_file.ok_or(ApiError::Unavailable)?;
        let status = callback(value.as_cstr().as_ptr());
        if status == 0 { Ok(()) } else { Err(ApiError::Runtime(status)) }
    }

    pub unsafe fn clip_peek(&self, want_kind: i32, out: &mut [u8]) -> Result<i32> {
        if out.is_empty() { return Err(ApiError::InvalidArgument); }
        out.fill(0);
        let callback = self.clip_peek.ok_or(ApiError::Unavailable)?;
        let status = callback(want_kind, out.as_mut_ptr().cast::<c_char>(), out.len());
        if status >= 0 || status == -1 { Ok(status) } else { Err(ApiError::Runtime(status)) }
    }

    pub unsafe fn clip_count(&self) -> Result<usize> {
        let callback = self.clip_count.ok_or(ApiError::Unavailable)?;
        let count = callback();
        if count >= 0 { Ok(count as usize) } else { Err(ApiError::Runtime(count)) }
    }

    pub unsafe fn clip_clear(&self) -> Result<()> {
        let callback = self.clip_clear.ok_or(ApiError::Unavailable)?;
        callback();
        Ok(())
    }

    pub unsafe fn ime_request(&self, kind: u32, initial: &str) -> Result<i32> {
        if kind > 2 { return Err(ApiError::InvalidArgument); }
        let mut value = NulString::<256>::new();
        value.write(initial.as_bytes())?;
        let callback = self.ime_request.ok_or(ApiError::Unavailable)?;
        let request = callback(kind, value.as_cstr().as_ptr());
        if request > 0 { Ok(request) } else { Err(ApiError::Runtime(request)) }
    }

    pub unsafe fn ime_poll(&self, out: &mut [u8]) -> Result<i32> {
        if out.is_empty() { return Err(ApiError::InvalidArgument); }
        out.fill(0);
        let callback = self.ime_poll.ok_or(ApiError::Unavailable)?;
        Ok(callback(out.as_mut_ptr().cast::<c_char>(), out.len()))
    }

    pub unsafe fn ime_cancel(&self) -> Result<()> {
        let callback = self.ime_cancel.ok_or(ApiError::Unavailable)?;
        callback();
        Ok(())
    }

    pub unsafe fn font_scale_percent(&self) -> Result<i32> {
        let callback = self.font_scale_percent.ok_or(ApiError::Unavailable)?;
        Ok(callback())
    }

    pub unsafe fn now_ms(&self) -> Result<u64> { self.as_v7().now_ms() }
    pub unsafe fn write_file(&self, path: &str, data: &[u8]) -> Result<usize> {
        self.as_v7().write_file(path, data)
    }
    pub unsafe fn write_text(&self, path: &str, text: &str) -> Result<usize> {
        self.as_v7().write_text(path, text)
    }
    pub unsafe fn list_dir(&self, path: &str, out: &mut [u8]) -> Result<usize> {
        self.as_v7().list_dir(path, out)
    }
    pub unsafe fn remove_file(&self, path: &str) -> Result<()> {
        self.as_v7().remove_file(path)
    }
    pub unsafe fn draw_text_weighted(&self, x: i32, y: i32, text: &str, weight: u32) -> Result<()> {
        self.as_v7().draw_text_weighted(x, y, text, weight)
    }
    pub unsafe fn layout_split_weighted(&self, x: i32, y: i32, w: i32, h: i32,
                                        axis: u32, weights: &[u32], gap: u32,
                                        out: &mut [Rect]) -> Result<()> {
        self.as_v7().layout_split_weighted(x, y, w, h, axis, weights, gap, out)
    }
    pub unsafe fn measure_text(&self, text: &str, size_px: u32) -> Result<TextMetrics> {
        self.as_v7().measure_text(text, size_px)
    }
    pub unsafe fn draw_text_ex(&self, x: i32, y: i32, text: &str, size_px: u32,
                               weight: u32, fg: u16, bg: u16) -> Result<()> {
        self.as_v7().draw_text_ex(x, y, text, size_px, weight, fg, bg)
    }
    pub unsafe fn fill_rounded_rect(&self, x: i32, y: i32, w: i32, h: i32,
                                     radius: i32, colour: u16) -> Result<()> {
        self.as_v7().fill_rounded_rect(x, y, w, h, radius, colour)
    }
    pub unsafe fn draw_elevation(&self, x: i32, y: i32, w: i32, h: i32,
                                 radius: i32, level: u32) -> Result<()> {
        self.as_v7().draw_elevation(x, y, w, h, radius, level)
    }
}

impl ApiV9 {
    fn as_v8(&self) -> ApiV8 {
        ApiV8 { raw: self.raw.cast::<ApiV8Raw>() }
    }

    fn as_v7(&self) -> ApiV7 {
        ApiV7 { raw: self.raw.cast::<ApiV7Raw>() }
    }

    /// Resolves `host` (IPv4 literal or DNS name) into `out`, returning the
    /// dotted-IPv4 length. Fails with NET_ERR_PERM without net.internet.
    pub unsafe fn net_resolve(&self, host: &str, out: &mut [u8]) -> Result<usize> {
        if out.is_empty() {
            return Err(ApiError::InvalidArgument);
        }
        out.fill(0);
        let mut value = NulString::<256>::new();
        value.write(host.as_bytes())?;
        let callback = self.net_resolve.ok_or(ApiError::Unavailable)?;
        let status = callback(
            value.as_cstr().as_ptr(),
            out.as_mut_ptr().cast::<c_char>(),
            out.len(),
        );
        if status > 0 {
            Ok(status as usize)
        } else {
            Err(ApiError::Runtime(status))
        }
    }

    /// Opens a non-blocking TCP/UDP socket to `host:port` and returns its
    /// handle (> 0). Poll `net_state` until NET_OPEN before sending.
    pub unsafe fn net_open(&self, kind: i32, host: &str, port: u16) -> Result<i32> {
        if kind != NET_TCP && kind != NET_UDP {
            return Err(ApiError::InvalidArgument);
        }
        let mut value = NulString::<256>::new();
        value.write(host.as_bytes())?;
        let callback = self.net_open.ok_or(ApiError::Unavailable)?;
        let handle = callback(kind, value.as_cstr().as_ptr(), port);
        if handle > 0 {
            Ok(handle)
        } else {
            Err(ApiError::Runtime(handle))
        }
    }

    /// Returns NET_OPEN or NET_CONNECTING; a negative QEAF_NET_ERR_* is Err.
    pub unsafe fn net_state(&self, handle: i32) -> Result<i32> {
        let callback = self.net_state.ok_or(ApiError::Unavailable)?;
        let status = callback(handle);
        if status >= 0 {
            Ok(status)
        } else {
            Err(ApiError::Runtime(status))
        }
    }

    /// Sends up to `data.len()` bytes and returns the bytes accepted.
    pub unsafe fn net_send(&self, handle: i32, data: &[u8]) -> Result<usize> {
        let callback = self.net_send.ok_or(ApiError::Unavailable)?;
        let status = callback(handle, data.as_ptr().cast::<c_void>(), data.len());
        if status >= 0 {
            Ok(status as usize)
        } else {
            Err(ApiError::Runtime(status))
        }
    }

    /// Receives into `out`; 0 means the peer closed the stream.
    pub unsafe fn net_recv(&self, handle: i32, out: &mut [u8]) -> Result<usize> {
        let callback = self.net_recv.ok_or(ApiError::Unavailable)?;
        let status = callback(handle, out.as_mut_ptr().cast::<c_void>(), out.len());
        if status >= 0 {
            Ok(status as usize)
        } else {
            Err(ApiError::Runtime(status))
        }
    }

    /// Closes the socket and releases its handle slot.
    pub unsafe fn net_close(&self, handle: i32) -> Result<()> {
        let callback = self.net_close.ok_or(ApiError::Unavailable)?;
        let status = callback(handle);
        if status == 0 {
            Ok(())
        } else {
            Err(ApiError::Runtime(status))
        }
    }

    pub unsafe fn clip_set_text(&self, text: &str) -> Result<()> {
        self.as_v8().clip_set_text(text)
    }
    pub unsafe fn clip_set_uri(&self, uri: &str) -> Result<()> {
        self.as_v8().clip_set_uri(uri)
    }
    pub unsafe fn clip_set_file(&self, path: &str) -> Result<()> {
        self.as_v8().clip_set_file(path)
    }
    pub unsafe fn clip_peek(&self, want_kind: i32, out: &mut [u8]) -> Result<i32> {
        self.as_v8().clip_peek(want_kind, out)
    }
    pub unsafe fn clip_count(&self) -> Result<usize> {
        self.as_v8().clip_count()
    }
    pub unsafe fn clip_clear(&self) -> Result<()> {
        self.as_v8().clip_clear()
    }
    pub unsafe fn ime_request(&self, kind: u32, initial: &str) -> Result<i32> {
        self.as_v8().ime_request(kind, initial)
    }
    pub unsafe fn ime_poll(&self, out: &mut [u8]) -> Result<i32> {
        self.as_v8().ime_poll(out)
    }
    pub unsafe fn ime_cancel(&self) -> Result<()> {
        self.as_v8().ime_cancel()
    }
    pub unsafe fn font_scale_percent(&self) -> Result<i32> {
        self.as_v8().font_scale_percent()
    }
    pub unsafe fn now_ms(&self) -> Result<u64> {
        self.as_v7().now_ms()
    }
    pub unsafe fn write_file(&self, path: &str, data: &[u8]) -> Result<usize> {
        self.as_v7().write_file(path, data)
    }
    pub unsafe fn write_text(&self, path: &str, text: &str) -> Result<usize> {
        self.as_v7().write_text(path, text)
    }
    pub unsafe fn list_dir(&self, path: &str, out: &mut [u8]) -> Result<usize> {
        self.as_v7().list_dir(path, out)
    }
    pub unsafe fn remove_file(&self, path: &str) -> Result<()> {
        self.as_v7().remove_file(path)
    }
    pub unsafe fn draw_text_weighted(&self, x: i32, y: i32, text: &str, weight: u32) -> Result<()> {
        self.as_v7().draw_text_weighted(x, y, text, weight)
    }
    pub unsafe fn layout_split_weighted(&self, x: i32, y: i32, w: i32, h: i32,
                                        axis: u32, weights: &[u32], gap: u32,
                                        out: &mut [Rect]) -> Result<()> {
        self.as_v7().layout_split_weighted(x, y, w, h, axis, weights, gap, out)
    }
    pub unsafe fn measure_text(&self, text: &str, size_px: u32) -> Result<TextMetrics> {
        self.as_v7().measure_text(text, size_px)
    }
    pub unsafe fn draw_text_ex(&self, x: i32, y: i32, text: &str, size_px: u32,
                               weight: u32, fg: u16, bg: u16) -> Result<()> {
        self.as_v7().draw_text_ex(x, y, text, size_px, weight, fg, bg)
    }
    pub unsafe fn fill_rounded_rect(&self, x: i32, y: i32, w: i32, h: i32,
                                     radius: i32, colour: u16) -> Result<()> {
        self.as_v7().fill_rounded_rect(x, y, w, h, radius, colour)
    }
    pub unsafe fn draw_elevation(&self, x: i32, y: i32, w: i32, h: i32,
                                 radius: i32, level: u32) -> Result<()> {
        self.as_v7().draw_elevation(x, y, w, h, radius, level)
    }
}

impl ApiV10 {
    fn as_v9(&self) -> ApiV9 {
        ApiV9 { raw: self.raw.cast::<ApiV9Raw>() }
    }

    /// Shows an OS overlay pill and returns its OS-assigned id. Requires the
    /// ui.overlay permission.
    pub unsafe fn overlay_show(&self, info: &OverlayInfo) -> Result<u32> {
        let callback = self.overlay_show.ok_or(ApiError::Unavailable)?;
        let mut id = 0u32;
        let status = callback(info, &mut id);
        if status == 0 {
            Ok(id)
        } else {
            Err(ApiError::Runtime(status))
        }
    }

    /// Replaces title/detail/progress/state of an existing overlay.
    pub unsafe fn overlay_update(&self, id: u32, info: &OverlayInfo) -> Result<()> {
        let callback = self.overlay_update.ok_or(ApiError::Unavailable)?;
        let status = callback(id, info);
        if status == 0 {
            Ok(())
        } else {
            Err(ApiError::Runtime(status))
        }
    }

    /// Removes one overlay immediately.
    pub unsafe fn overlay_hide(&self, id: u32) -> Result<()> {
        let callback = self.overlay_hide.ok_or(ApiError::Unavailable)?;
        let status = callback(id);
        if status == 0 {
            Ok(())
        } else {
            Err(ApiError::Runtime(status))
        }
    }

    /// Reads and clears pending user actions (OVERLAY_ACTION_*).
    pub unsafe fn overlay_poll(&self, id: u32) -> Result<u32> {
        let callback = self.overlay_poll.ok_or(ApiError::Unavailable)?;
        let mut bits = 0u32;
        let status = callback(id, &mut bits);
        if status == 0 {
            Ok(bits)
        } else {
            Err(ApiError::Runtime(status))
        }
    }

    pub unsafe fn net_resolve(&self, host: &str, out: &mut [u8]) -> Result<usize> {
        self.as_v9().net_resolve(host, out)
    }
}

impl ApiV11 {
    /// Opens a PCM stream (1 = playback, 2 = capture) and returns its handle.
    pub unsafe fn audio_open(&self, direction: u32, rate: u32, channels: u32) -> Result<i32> {
        let callback = self.audio_open.ok_or(ApiError::Unavailable)?;
        let handle = callback(direction, rate, channels);
        if handle > 0 { Ok(handle) } else { Err(ApiError::Runtime(handle)) }
    }

    /// Non-blocking PCM write; returns bytes accepted.
    pub unsafe fn audio_write(&self, stream: i32, pcm: &[u8]) -> Result<i32> {
        let callback = self.audio_write.ok_or(ApiError::Unavailable)?;
        let status = callback(stream, pcm.as_ptr().cast::<c_void>(), pcm.len());
        if status >= 0 { Ok(status) } else { Err(ApiError::Runtime(status)) }
    }

    /// Non-blocking PCM read into `out`; returns bytes read.
    pub unsafe fn audio_read(&self, stream: i32, out: &mut [u8]) -> Result<i32> {
        let callback = self.audio_read.ok_or(ApiError::Unavailable)?;
        let status = callback(stream, out.as_mut_ptr().cast::<c_void>(), out.len());
        if status >= 0 { Ok(status) } else { Err(ApiError::Runtime(status)) }
    }

    pub unsafe fn audio_close(&self, stream: i32) -> Result<()> {
        let callback = self.audio_close.ok_or(ApiError::Unavailable)?;
        let status = callback(stream);
        if status == 0 { Ok(()) } else { Err(ApiError::Runtime(status)) }
    }

    pub unsafe fn audio_set_volume(&self, level: u32) -> Result<()> {
        let callback = self.audio_set_volume.ok_or(ApiError::Unavailable)?;
        let status = callback(level);
        if status == 0 { Ok(()) } else { Err(ApiError::Runtime(status)) }
    }

    pub unsafe fn audio_get_volume(&self) -> Result<i32> {
        let callback = self.audio_get_volume.ok_or(ApiError::Unavailable)?;
        let status = callback();
        if status >= 0 { Ok(status) } else { Err(ApiError::Runtime(status)) }
    }

    pub unsafe fn audio_set_route(&self, route: u32) -> Result<()> {
        let callback = self.audio_set_route.ok_or(ApiError::Unavailable)?;
        let status = callback(route);
        if status == 0 { Ok(()) } else { Err(ApiError::Runtime(status)) }
    }

    /// Copies the NUL-terminated audio status line into `out`.
    pub unsafe fn audio_status(&self, out: &mut [u8]) -> Result<usize> {
        if out.is_empty() { return Err(ApiError::InvalidArgument); }
        out.fill(0);
        let callback = self.audio_status.ok_or(ApiError::Unavailable)?;
        let status = callback(out.as_mut_ptr().cast::<c_char>(), out.len());
        if status >= 0 { Ok(status as usize) } else { Err(ApiError::Runtime(status)) }
    }
}

impl ApiV12 {
    /// Fills and returns the OS GPU description. Requires gpu.use.
    pub unsafe fn gpu_info(&self) -> Result<GpuInfo> {
        let callback = self.gpu_info.ok_or(ApiError::Unavailable)?;
        let mut info = GpuInfo::default();
        let status = callback(&mut info);
        if status == 0 { Ok(info) } else { Err(ApiError::Runtime(status)) }
    }

    /// Runs the validated GPU fill job and returns the first output word.
    pub unsafe fn gpu_fill_test(&self, size: u32, pattern: u32) -> Result<u32> {
        let callback = self.gpu_fill_test.ok_or(ApiError::Unavailable)?;
        let mut first = 0u32;
        let status = callback(size, pattern, &mut first);
        if status == 0 { Ok(first) } else { Err(ApiError::Runtime(status)) }
    }
}

impl ApiV13 {
    /// Starts an HTTP/HTTPS request and returns its handle (1..=4).
    /// `method` is 1 GET, 2 POST, 3 PUT, 4 DELETE, 5 PATCH, 6 HEAD, 7 OPTIONS.
    pub unsafe fn http_start(
        &self,
        method: i32,
        url: &str,
        headers: &str,
        body: &[u8],
    ) -> Result<i32> {
        if !(1..=7).contains(&method) { return Err(ApiError::InvalidArgument); }
        let mut url_text = NulString::<2048>::new();
        url_text.write(url.as_bytes())?;
        let mut header_text = NulString::<4096>::new();
        header_text.write(headers.as_bytes())?;
        let callback = self.http_start.ok_or(ApiError::Unavailable)?;
        let body_ptr = if body.is_empty() { ptr::null() } else { body.as_ptr().cast::<c_void>() };
        let handle = callback(
            method,
            url_text.as_cstr().as_ptr(),
            header_text.as_cstr().as_ptr(),
            body_ptr,
            body.len(),
        );
        if handle > 0 { Ok(handle) } else { Err(ApiError::Runtime(handle)) }
    }

    /// Polls a request: 0 pending, 1 complete, negative QEAF_HTTP_SVC_ERR_*.
    pub unsafe fn http_poll(&self, handle: i32) -> Result<i32> {
        let callback = self.http_poll.ok_or(ApiError::Unavailable)?;
        let status = callback(handle);
        if status >= 0 { Ok(status) } else { Err(ApiError::Runtime(status)) }
    }

    /// Returns the HTTP status code once complete; negative while pending.
    pub unsafe fn http_status(&self, handle: i32) -> Result<i32> {
        let callback = self.http_status.ok_or(ApiError::Unavailable)?;
        let status = callback(handle);
        if status >= 0 { Ok(status) } else { Err(ApiError::Runtime(status)) }
    }

    /// Copies response header `name` into `out`; 0 means the header is absent.
    pub unsafe fn http_header(&self, handle: i32, name: &str, out: &mut [u8]) -> Result<usize> {
        if out.is_empty() { return Err(ApiError::InvalidArgument); }
        out.fill(0);
        let mut key = NulString::<128>::new();
        key.write(name.as_bytes())?;
        let callback = self.http_header.ok_or(ApiError::Unavailable)?;
        let status = callback(handle, key.as_cstr().as_ptr(), out.as_mut_ptr().cast::<c_char>(), out.len());
        if status >= 0 { Ok(status as usize) } else { Err(ApiError::Runtime(status)) }
    }

    /// Reads response body bytes into `out`; 0 at end of body.
    pub unsafe fn http_read(&self, handle: i32, out: &mut [u8]) -> Result<usize> {
        let callback = self.http_read.ok_or(ApiError::Unavailable)?;
        let status = callback(handle, out.as_mut_ptr().cast::<c_void>(), out.len());
        if status >= 0 { Ok(status as usize) } else { Err(ApiError::Runtime(status)) }
    }

    pub unsafe fn http_close(&self, handle: i32) -> Result<()> {
        let callback = self.http_close.ok_or(ApiError::Unavailable)?;
        let status = callback(handle);
        if status == 0 { Ok(()) } else { Err(ApiError::Runtime(status)) }
    }

    /// Starts a gRPC unary call over HTTPS/HTTP2 and returns its handle.
    pub unsafe fn grpc_call(
        &self,
        url: &str,
        request: &[u8],
        metadata: &str,
        response: &mut [u8],
    ) -> Result<i32> {
        if response.is_empty() { return Err(ApiError::InvalidArgument); }
        let mut url_text = NulString::<2048>::new();
        url_text.write(url.as_bytes())?;
        let mut meta_text = NulString::<4096>::new();
        meta_text.write(metadata.as_bytes())?;
        let callback = self.grpc_call.ok_or(ApiError::Unavailable)?;
        let request_ptr = if request.is_empty() { ptr::null() } else { request.as_ptr().cast::<c_void>() };
        let handle = callback(
            url_text.as_cstr().as_ptr(),
            request_ptr,
            request.len(),
            meta_text.as_cstr().as_ptr(),
            response.as_mut_ptr().cast::<c_void>(),
            response.len(),
        );
        if handle > 0 { Ok(handle) } else { Err(ApiError::Runtime(handle)) }
    }

    /// Polls a gRPC call. `Err(Runtime(GRPC_ERR_AGAIN))` means still pending;
    /// `Ok(len)` means complete (len is the response message length, 0 for an
    /// empty message); other negative codes are errors.
    pub unsafe fn grpc_poll(&self, handle: i32) -> Result<i32> {
        let callback = self.grpc_poll.ok_or(ApiError::Unavailable)?;
        let status = callback(handle);
        if status >= 0 { Ok(status) } else { Err(ApiError::Runtime(status)) }
    }

    /// Returns the grpc-status code once complete.
    pub unsafe fn grpc_status(&self, handle: i32) -> Result<i32> {
        let callback = self.grpc_status.ok_or(ApiError::Unavailable)?;
        let status = callback(handle);
        if status >= 0 { Ok(status) } else { Err(ApiError::Runtime(status)) }
    }

    /// Copies the grpc-message text into `out`.
    pub unsafe fn grpc_message(&self, handle: i32, out: &mut [u8]) -> Result<usize> {
        if out.is_empty() { return Err(ApiError::InvalidArgument); }
        out.fill(0);
        let callback = self.grpc_message.ok_or(ApiError::Unavailable)?;
        let status = callback(handle, out.as_mut_ptr().cast::<c_char>(), out.len());
        if status >= 0 { Ok(status as usize) } else { Err(ApiError::Runtime(status)) }
    }

    pub unsafe fn grpc_close(&self, handle: i32) -> Result<()> {
        let callback = self.grpc_close.ok_or(ApiError::Unavailable)?;
        let status = callback(handle);
        if status == 0 { Ok(()) } else { Err(ApiError::Runtime(status)) }
    }
}

impl ApiV14 {
    /// Copies the NUL-terminated Bluetooth adapter status line into `out`.
    pub unsafe fn bt_info(&self, out: &mut [u8]) -> Result<usize> {
        if out.is_empty() { return Err(ApiError::InvalidArgument); }
        out.fill(0);
        let callback = self.bt_info.ok_or(ApiError::Unavailable)?;
        let status = callback(out.as_mut_ptr().cast::<c_char>(), out.len());
        if status >= 0 { Ok(status as usize) } else { Err(ApiError::Runtime(status)) }
    }

    /// Starts device discovery with an optional name filter and returns a handle.
    pub unsafe fn bt_scan_start(&self, name_filter: &str) -> Result<i32> {
        let mut filter = NulString::<128>::new();
        filter.write(name_filter.as_bytes())?;
        let callback = self.bt_scan_start.ok_or(ApiError::Unavailable)?;
        let handle = callback(filter.as_cstr().as_ptr());
        if handle > 0 { Ok(handle) } else { Err(ApiError::Runtime(handle)) }
    }

    /// Polls a scan: > 0 line length, 0 working, QEAF_BT_ERR_DONE (-11) at end.
    pub unsafe fn bt_scan_poll(&self, scan: i32, out: &mut [u8]) -> Result<i32> {
        if out.is_empty() { return Err(ApiError::InvalidArgument); }
        out.fill(0);
        let callback = self.bt_scan_poll.ok_or(ApiError::Unavailable)?;
        let status = callback(scan, out.as_mut_ptr().cast::<c_char>(), out.len());
        if status >= 0 { Ok(status) } else { Err(ApiError::Runtime(status)) }
    }

    pub unsafe fn bt_scan_stop(&self, scan: i32) -> Result<()> {
        let callback = self.bt_scan_stop.ok_or(ApiError::Unavailable)?;
        let status = callback(scan);
        if status == 0 { Ok(()) } else { Err(ApiError::Runtime(status)) }
    }

    /// Opens an RFCOMM connection to `address` ("AA:BB:CC:DD:EE:FF").
    pub unsafe fn bt_open(&self, address: &str, channel: u16) -> Result<i32> {
        let mut addr = NulString::<32>::new();
        addr.write(address.as_bytes())?;
        let callback = self.bt_open.ok_or(ApiError::Unavailable)?;
        let handle = callback(addr.as_cstr().as_ptr(), channel);
        if handle > 0 { Ok(handle) } else { Err(ApiError::Runtime(handle)) }
    }

    /// Returns QEAF_BT_CONNECTING (0) or QEAF_BT_OPEN (1); negative is Err.
    pub unsafe fn bt_state(&self, conn: i32) -> Result<i32> {
        let callback = self.bt_state.ok_or(ApiError::Unavailable)?;
        let status = callback(conn);
        if status >= 0 { Ok(status) } else { Err(ApiError::Runtime(status)) }
    }

    pub unsafe fn bt_send(&self, conn: i32, data: &[u8]) -> Result<i32> {
        let callback = self.bt_send.ok_or(ApiError::Unavailable)?;
        let status = callback(conn, data.as_ptr().cast::<c_void>(), data.len());
        if status >= 0 { Ok(status) } else { Err(ApiError::Runtime(status)) }
    }

    pub unsafe fn bt_recv(&self, conn: i32, out: &mut [u8]) -> Result<i32> {
        let callback = self.bt_recv.ok_or(ApiError::Unavailable)?;
        let status = callback(conn, out.as_mut_ptr().cast::<c_void>(), out.len());
        if status >= 0 { Ok(status) } else { Err(ApiError::Runtime(status)) }
    }

    pub unsafe fn bt_close(&self, conn: i32) -> Result<()> {
        let callback = self.bt_close.ok_or(ApiError::Unavailable)?;
        let status = callback(conn);
        if status == 0 { Ok(()) } else { Err(ApiError::Runtime(status)) }
    }
}

#[cfg(all(test, not(qeapp_combined_crate)))]
mod tests {
    use super::*;

    static mut FILE_BYTES: [u8; 4] = *b"qeaf";
    static mut FREE_CALLS: usize = 0;

    unsafe extern "C" fn read_test_file(
        _path: *const c_char,
        out: *mut *mut c_void,
        size: *mut usize,
    ) -> i32 {
        unsafe {
            *out = core::ptr::addr_of_mut!(FILE_BYTES).cast();
            *size = 4;
        }
        0
    }

    unsafe extern "C" fn read_failed_file(
        _path: *const c_char,
        out: *mut *mut c_void,
        size: *mut usize,
    ) -> i32 {
        unsafe {
            *out = core::ptr::addr_of_mut!(FILE_BYTES).cast();
            *size = 4;
        }
        -7
    }

    unsafe extern "C" fn free_test_file(data: *mut c_void) {
        if data == core::ptr::addr_of_mut!(FILE_BYTES).cast::<c_void>() {
            unsafe { *core::ptr::addr_of_mut!(FREE_CALLS) += 1 };
        }
    }

    fn raw_api(read_file: ReadFileFn, free: FreeFn) -> ApiV5Raw {
        ApiV5Raw {
            size: core::mem::size_of::<ApiV5Raw>() as u32,
            abi_version: 5,
            log_utf8: None,
            draw_text: None,
            request_permission: None,
            read_file,
            free,
            blit_pixels: None,
            read_file_part: None,
            draw_text_weighted: None,
            layout_split_weighted: None,
        }
    }

    fn reset_free_calls() {
        unsafe { core::ptr::addr_of_mut!(FREE_CALLS).write(0) };
    }

    fn free_calls() -> usize {
        unsafe { core::ptr::addr_of!(FREE_CALLS).read() }
    }

    #[test]
    fn v9_table_requires_v9_size_and_net_permission_bit() {
        let mut raw: ApiV9Raw = unsafe { core::mem::zeroed() };
        raw.size = core::mem::size_of::<ApiV9Raw>() as u32;
        raw.abi_version = 9;
        let api = unsafe { ApiV9::from_raw((&raw as *const ApiV9Raw).cast::<ApiV9>()) }.unwrap();
        assert_eq!(api.version(), 9);
        assert!(matches!(
            unsafe { api.net_open(NET_TCP, "127.0.0.1", 80) },
            Err(ApiError::Unavailable)
        ));
        assert!(matches!(
            unsafe { api.net_open(99, "127.0.0.1", 80) },
            Err(ApiError::InvalidArgument)
        ));
        assert!(matches!(unsafe { api.net_state(1) }, Err(ApiError::Unavailable)));
        assert!(matches!(unsafe { api.net_close(1) }, Err(ApiError::Unavailable)));

        let mut short: ApiV9Raw = unsafe { core::mem::zeroed() };
        short.size = 224;
        short.abi_version = 9;
        assert!(matches!(
            unsafe { ApiV9::from_raw((&short as *const ApiV9Raw).cast::<ApiV9>()) },
            Err(ApiError::InvalidTable)
        ));
        assert_eq!(permission_bit("net.internet"), PERM_NET_INTERNET);
        assert_eq!(permission_bit("net.internet"), 32);
    }

    #[test]
    fn table_size_and_version_are_checked() {
        let mut raw = raw_api(None, None);
        let pointer = (&raw as *const ApiV5Raw).cast::<ApiV5>();
        assert_eq!(unsafe { ApiV5::from_raw(pointer) }.unwrap().version(), 5);
        raw.size -= 1;
        let pointer = (&raw as *const ApiV5Raw).cast::<ApiV5>();
        assert!(matches!(
            unsafe { ApiV5::from_raw(pointer) },
            Err(ApiError::InvalidTable)
        ));
        raw.size = core::mem::size_of::<ApiV5Raw>() as u32;
        raw.abi_version = 4;
        let pointer = (&raw as *const ApiV5Raw).cast::<ApiV5>();
        assert!(matches!(
            unsafe { ApiV5::from_raw(pointer) },
            Err(ApiError::InvalidTable)
        ));
        assert!(matches!(
            unsafe { ApiV5::from_raw(core::ptr::null()) },
            Err(ApiError::InvalidTable)
        ));
    }

    #[test]
    fn nul_string_accepts_utf8_and_rejects_invalid_text() {
        let mut text = NulString::<16>::new();
        assert_eq!(text.write("Xin chào".as_bytes()), Ok(()));
        assert_eq!(text.as_bytes(), "Xin chào".as_bytes());
        assert_eq!(text.as_cstr().to_bytes(), b"Xin ch\xc3\xa0o");
        assert_eq!(text.write(b"bad\0text"), Err(ApiError::InvalidText));
        assert_eq!(text.write(b"\xff"), Err(ApiError::InvalidText));
        assert_eq!(text.write(b"1234567890123456"), Err(ApiError::TooLong));
    }

    #[test]
    fn file_buffer_releases_successful_read_on_drop() {
        reset_free_calls();
        let raw = raw_api(Some(read_test_file), Some(free_test_file));
        let api = unsafe { ApiV5::from_raw((&raw as *const ApiV5Raw).cast::<ApiV5>()).unwrap() };
        let buffer = unsafe { api.read_file("probe.bin") }.unwrap();
        assert_eq!(buffer.len(), 4);
        assert_eq!(buffer.as_slice(), b"qeaf");
        assert_eq!(free_calls(), 0);
        drop(buffer);
        assert_eq!(free_calls(), 1);
    }

    #[test]
    fn failed_read_releases_partial_runtime_buffer() {
        reset_free_calls();
        let raw = raw_api(Some(read_failed_file), Some(free_test_file));
        let api = unsafe { ApiV5::from_raw((&raw as *const ApiV5Raw).cast::<ApiV5>()).unwrap() };
        assert!(matches!(
            unsafe { api.read_file("probe.bin") },
            Err(ApiError::Runtime(-7))
        ));
        assert_eq!(free_calls(), 1);
    }
}
