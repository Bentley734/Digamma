//! Digamma's VODKA phone adapter. SPDX-License-Identifier: GPL-3.0-only
//! Uses the larp-phone-mod screen transport. All emulation stays on this worker.
use crate::phone_screen::{self as screen, PhoneApp, diag_log};
use std::os::windows::ffi::{OsStrExt, OsStringExt};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, Ordering};
use std::time::{Duration, Instant};
use windows_sys::Win32::System::LibraryLoader::{
    GetModuleFileNameW, GetProcAddress, LoadLibraryExW,
    LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR, LOAD_LIBRARY_SEARCH_SYSTEM32,
};
use windows_sys::Win32::UI::Input::KeyboardAndMouse::GetAsyncKeyState;
use windows_sys::Win32::UI::WindowsAndMessaging::{GetForegroundWindow, GetWindowThreadProcessId};

const WIDTH: u32 = 864;
const HEIGHT: u32 = 1536;
type Update = unsafe extern "C" fn(i32, *mut *const u8) -> i32;
const FRAME_PAD_LOCKED: i32 = 2; // pc/player.h
static PAD_LOCKED: AtomicBool = AtomicBool::new(false);

pub(super) fn pad_locked() -> bool {
    PAD_LOCKED.load(Ordering::Acquire)
}

fn player_path() -> Option<PathBuf> {
    let mut buf = vec![0u16; 32768];
    let module = crate::MODULE.load(Ordering::Acquire);
    // SAFETY: the runtime keeps the mod loaded until process exit.
    let n = unsafe { GetModuleFileNameW(module, buf.as_mut_ptr(), buf.len() as u32) } as usize;
    if n == 0 || n >= buf.len() { return None; }
    let path = PathBuf::from(std::ffi::OsString::from_wide(&buf[..n]));
    Some(path.parent()?.join("Digamma").join("Player.dll"))
}

fn load_player(path: &Path) -> Option<Update> {
    if !path.is_absolute() { return None; }
    let wide: Vec<u16> = path.as_os_str().encode_wide().chain(Some(0)).collect();
    // SAFETY: absolute path to the companion we build, with restricted dependency lookup.
    let dll = unsafe { LoadLibraryExW(wide.as_ptr(), std::ptr::null_mut(),
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32) };
    if dll.is_null() { return None; }
    // SAFETY: pc/player.h declares this function and its lifetime. The module
    // stays loaded for the session, including when the phone is put away.
    let func = unsafe { GetProcAddress(dll, c"digamma_update".as_ptr().cast()) }?;
    Some(unsafe { std::mem::transmute::<unsafe extern "system" fn() -> isize, Update>(func) })
}

fn update(player: Update, visible: bool) -> bool {
    let mut pixels = std::ptr::null();
    // SAFETY: only this worker accesses Player. The buffer is valid until the
    // next call, and submit_frame copies it into the renderer's owned storage.
    let result = unsafe { player(i32::from(visible), &mut pixels) };
    // An idle poll between frames retains the last frame's controller mode.
    if !visible || result != 0 {
        PAD_LOCKED.store(visible && result == FRAME_PAD_LOCKED, Ordering::Release);
    }
    if result > 0 && !pixels.is_null() {
        let bgra = unsafe { std::slice::from_raw_parts(pixels, (WIDTH * HEIGHT * 4) as usize) };
        screen::submit_frame(WIDTH, HEIGHT, bgra);
    }
    result >= 0
}

pub(super) fn start_background_thread() {
    if let Err(e) = std::thread::Builder::new().name("Digamma".into()).spawn(run) {
        diag_log(&format!("Cannot start Digamma: {e}"));
    }
}

fn run() {
    let mut player = None;
    let mut active = false;
    let mut toggle_held = false;
    let mut poll = Instant::now();
    let mut check_window = Instant::now();
    loop {
        if Instant::now() >= check_window {
            crate::input::subclass();
            check_window = Instant::now() + Duration::from_secs(1);
        }
        let mut pid = 0;
        // SAFETY: standard Win32 foreground and function-key queries.
        unsafe { GetWindowThreadProcessId(GetForegroundWindow(), &mut pid); }
        let focus = pid == std::process::id();
        let key = focus && unsafe { GetAsyncKeyState(crate::toggle_key()) < 0 };
        if Instant::now() >= poll || (key && !toggle_held) {
            screen::set_phone_open(super::hooks::poll_phone_open());
            poll = Instant::now() + Duration::from_millis(100);
        }
        if key && !toggle_held {
            if screen::is_youtube_open() { screen::open_app(PhoneApp::None); }
            else if screen::is_phone_open() { screen::open_app(PhoneApp::Digamma); }
        }
        toggle_held = key;
        let visible = focus && screen::is_youtube_open();
        if visible && player.is_none() {
            player = player_path().and_then(|p| load_player(&p));
            if player.is_none() {
                diag_log("Missing or incompatible Digamma/Player.dll");
                screen::open_app(PhoneApp::None);
            }
        }
        if let Some(f) = player {
            if !visible && active { update(f, false); }
            if visible && !update(f, true) { screen::open_app(PhoneApp::None); }
        }
        active = visible;
        // The C player polls keyboard and XInput state itself. Discard mouse events.
        let _ = screen::take_inputs();
        std::thread::sleep(Duration::from_millis(if visible { 3 } else { 25 }));
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    // Exported only by the optional VODKA Agility SDK test executable.
    #[unsafe(no_mangle)]
    pub static D3D12SDKVersion: u32 = 620;
    #[unsafe(no_mangle)]
    pub static D3D12SDKPath: &u8 = &b".\\D3D12\\\0"[0];

    #[test]
    fn back_event_does_not_dismiss_digamma() {
        use super::super::hooks::{handle_app_event, joaat_case, joaat_lower};
        unsafe extern "C" fn locked(_: i32, _: *mut *const u8) -> i32 { FRAME_PAD_LOCKED }
        unsafe extern "C" fn idle(_: i32, _: *mut *const u8) -> i32 { 0 }
        unsafe extern "C" fn unlocked(_: i32, _: *mut *const u8) -> i32 { 1 }
        screen::open_app(PhoneApp::Digamma);
        // The temporary exit event also arrives when B is held in the game list.
        for hash in [0xde4d21cb, joaat_case(b"TEMP_EXIT_SCREEN"), joaat_lower(b"TEMP_EXIT_SCREEN")] {
            handle_app_event(hash);
            assert!(screen::is_youtube_open());
        }
        assert!(update(locked, true) && update(idle, true));
        for hash in [joaat_case(b"EXIT"), joaat_lower(b"EXIT"), 0xde4d21cb] {
            handle_app_event(hash);
            assert!(screen::is_youtube_open());
        }
        assert!(update(idle, false) && !pad_locked());
        assert!(update(locked, true) && update(unlocked, true) && !pad_locked());
        handle_app_event(joaat_lower(b"EXIT"));
        assert!(!screen::is_youtube_open());
    }

    #[test]
    fn cached_game_matches_the_upstream_phone_renderer() {
        use windows_sys::Win32::System::LibraryLoader::LOAD_LIBRARY_AS_IMAGE_RESOURCE;
        use windows_sys::Win32::Foundation::FreeLibrary;
        let Some(path) = std::env::var_os("DIGAMMA_TEST_IMAGE") else {
            eprintln!("DIGAMMA_TEST_IMAGE unset: skipped");
            return;
        };
        assert_eq!(Path::new(&path).file_name().unwrap(), crate::TITLE_IMAGE);
        let length = std::fs::metadata(&path).unwrap().len() as usize;
        let wide: Vec<u16> = path.encode_wide().chain(Some(0)).collect();
        // Map for read-only compatibility checks. No title code is executed.
        unsafe {
            let image = LoadLibraryExW(wide.as_ptr(), std::ptr::null_mut(), LOAD_LIBRARY_AS_IMAGE_RESOURCE);
            assert!(!image.is_null());
            let matches = super::super::hooks::prologues_intact(image as usize & !0xffff, length);
            FreeLibrary(image);
            matches.unwrap();
        }
    }

    #[test]
    fn real_player_supplies_a_native_phone_frame() {
        let path = std::env::var_os("DIGAMMA_TEST_PLAYER").expect("set test player");
        let player = load_player(Path::new(&path)).unwrap();
        let mut p = std::ptr::null();
        assert_eq!(unsafe { player(1, &mut p) }, 1);
        assert!(!p.is_null());
        let bytes = unsafe { std::slice::from_raw_parts(p, (WIDTH * HEIGHT * 4) as usize) };
        // The default iPhone-style library has a blue selected row, in BGRX.
        assert!(bytes.chunks_exact(4).filter(|px| px[..3] == [237, 116, 0]).count() > 10000);
        assert!(update(player, false));
        assert!(update(player, true));
        assert!(update(player, false));
    }
}
