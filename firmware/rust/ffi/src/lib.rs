//! C interface of the core. See `include/opensyncbox.h`.
#![no_std]

use core::slice;

use opensyncbox_core::MAX_ZONES;
use opensyncbox_core::colour::Transfer;
use opensyncbox_core::ddp;
use opensyncbox_core::engine::Engine;
use opensyncbox_core::frame;
use opensyncbox_core::settings::Setting;
use opensyncbox_core::strip::{self, BYTES_PER_ZONE};

const _: () = assert!(MAX_ZONES * BYTES_PER_ZONE == 1536, "update OSB_STRIP_BYTES");
const _: () = assert!(Setting::ALL.len() == 24, "update OSB_SETTINGS");
const _: () = assert!(frame::OPEN_LEN == 4416, "update OSB_FRAME_OPEN");
const _: () = assert!(frame::STOCK_LEN == 768, "update OSB_FRAME_STOCK");
const _: () = assert!(ddp::MAX_LEN == 206, "update OSB_DDP_MAX");

#[repr(C)]
pub struct Info {
    signal: u8,
    /// 0 SDR, 1 HDR10, 2 HLG.
    transfer: u8,
    refresh: u8,
    esp32_version: u8,
    width: u16,
    height: u16,
    dropouts: u16,
    /// The strip shows colours from the network.
    live: u8,
    still: u8,
}

/// Each colour is 0xRRGGBB. A negative value has not changed.
#[repr(C)]
pub struct Ambient {
    left: i32,
    right: i32,
    brightness: i32,
}

#[panic_handler]
fn panic(_: &core::panic::PanicInfo) -> ! {
    // Stops feeding the watchdog, which then restarts the box.
    #[allow(clippy::empty_loop)]
    loop {}
}

static mut ENGINE: Engine = Engine::blank();

/// # Safety
/// Call it once. The returned engine must only be used by one thread at a time.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn osb_start() -> *mut Engine {
    let engine = &raw mut ENGINE;
    unsafe { (*engine).start() };
    engine
}

/// # Safety
/// `buffer` must be writable for `len` bytes.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn osb_prepare(buffer: *mut u8, len: usize) {
    frame::prepare(unsafe { slice::from_raw_parts_mut(buffer, len) });
}

/// # Safety
/// `data` must be readable for `len` bytes.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn osb_crc16(data: *const u8, len: usize) -> u16 {
    frame::crc16(unsafe { slice::from_raw_parts(data, len) })
}

/// Returns 1 for a picture, 0 for a frame without one, -1 for a frame that cannot be trusted.
///
/// # Safety
/// `engine` must come from [`osb_start`] and `buffer` must be readable for `len` bytes.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn osb_push(engine: *mut Engine, buffer: *const u8, len: usize, now: u32) -> i32 {
    let (engine, buffer) = unsafe { (&mut *engine, slice::from_raw_parts(buffer, len)) };
    match frame::parse(buffer) {
        Ok(frame) => {
            engine.push(&frame, now);
            i32::from(!frame.cells.is_empty())
        }
        Err(_) => -1,
    }
}

/// # Safety
/// `engine` must come from [`osb_start`].
#[unsafe(no_mangle)]
pub unsafe extern "C" fn osb_tick(engine: *mut Engine, now: u32) {
    unsafe { &mut *engine }.tick(now);
}

/// Writes the bytes for the strip and returns how many.
///
/// # Safety
/// `engine` must come from [`osb_start`] and `out` must be writable for `len` bytes.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn osb_encode(engine: *const Engine, out: *mut u8, len: usize) -> usize {
    let (engine, out) = unsafe { (&*engine, slice::from_raw_parts_mut(out, len)) };
    strip::encode(engine.output(), engine.order(), out)
}

/// R, G and B of every zone. Writes their number to `zones`.
///
/// # Safety
/// `engine` must come from [`osb_start`] and `zones` must be writable. The colours change at the next tick.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn osb_colours(engine: *const Engine, zones: *mut u32) -> *const u8 {
    let output = unsafe { &*engine }.output();
    unsafe { *zones = (output.len() / 3) as u32 };
    output.as_ptr()
}

/// # Safety
/// `engine` must come from [`osb_start`].
#[unsafe(no_mangle)]
pub unsafe extern "C" fn osb_get(engine: *const Engine, setting: u8) -> i32 {
    let engine = unsafe { &*engine };
    Setting::from_id(setting).map_or(0, |s| engine.get(s))
}

/// # Safety
/// `engine` must come from [`osb_start`].
#[unsafe(no_mangle)]
pub unsafe extern "C" fn osb_set(engine: *mut Engine, setting: u8, value: i32) {
    if let Some(setting) = Setting::from_id(setting) {
        unsafe { &mut *engine }.set(setting, value);
    }
}

/// Gives the change just made by [`osb_set`] its own length. Zero shows it at once.
///
/// # Safety
/// `engine` must come from [`osb_start`].
#[unsafe(no_mangle)]
pub unsafe extern "C" fn osb_fade(engine: *mut Engine, milliseconds: u32) {
    unsafe { &mut *engine }.fade(milliseconds);
}

/// Shows the colours of a DDP packet. Returns 1, or 0 for a packet that cannot be used.
///
/// # Safety
/// `engine` must come from [`osb_start`] and `data` must be readable for `len` bytes.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn osb_ddp(engine: *mut Engine, data: *const u8, len: usize, now: u32) -> i32 {
    let (engine, data) = unsafe { (&mut *engine, slice::from_raw_parts(data, len)) };
    match ddp::parse(data) {
        Ok(packet) => {
            engine.live(&packet, now);
            1
        }
        Err(_) => 0,
    }
}

/// Gives the edge colours and the brightness of the picture. Returns 0 when nothing is worth telling yet.
///
/// # Safety
/// `engine` must come from [`osb_start`] and `ambient` must be writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn osb_ambient(engine: *mut Engine, ambient: *mut Ambient, now: u32) -> i32 {
    let Some(report) = unsafe { &mut *engine }.ambient(now) else { return 0 };
    let colour = |rgb: Option<[u8; 3]>| rgb.map_or(-1, |[r, g, b]| i32::from_be_bytes([0, r, g, b]));
    let told = Ambient {
        left: colour(report.left),
        right: colour(report.right),
        brightness: report.brightness.map_or(-1, i32::from),
    };
    unsafe { ambient.write(told) };
    1
}

/// Shows a test pattern. `colour` is 0xRRGGBB.
///
/// # Safety
/// `engine` must come from [`osb_start`].
#[unsafe(no_mangle)]
pub unsafe extern "C" fn osb_test(engine: *mut Engine, first: u32, count: u32, colour: u32, now: u32) {
    let [_, red, green, blue] = colour.to_be_bytes();
    unsafe { &mut *engine }.test(first as usize, count as usize, [red, green, blue], now);
}

/// Gives the lowest and highest values of a setting.
///
/// # Safety
/// `min` and `max` must be writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn osb_range(setting: u8, min: *mut i32, max: *mut i32) {
    let range = Setting::from_id(setting).map_or((0, 0, 0), Setting::range);
    unsafe {
        min.write(range.0);
        max.write(range.1);
    }
}

/// # Safety
/// `engine` must come from [`osb_start`] and `info` must be writable.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn osb_info(engine: *const Engine, info: *mut Info) {
    let engine = unsafe { &*engine };
    let status = engine.status();
    let info_now = Info {
        signal: engine.has_signal().into(),
        transfer: match engine.transfer() {
            Transfer::Sdr => 0,
            Transfer::Hdr10 => 1,
            Transfer::Hlg => 2,
        },
        refresh: status.map_or(0, |s| s.refresh),
        esp32_version: status.map_or(0, |s| s.version),
        width: status.map_or(0, |s| s.width),
        height: status.map_or(0, |s| s.height),
        dropouts: status.map_or(0, |s| s.dropouts),
        live: engine.is_live().into(),
        still: engine.is_still().into(),
    };
    unsafe { info.write(info_now) };
}
