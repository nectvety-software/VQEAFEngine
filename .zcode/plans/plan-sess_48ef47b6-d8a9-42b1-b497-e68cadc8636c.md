## Context

NovaLinux already has a real Chromium 158/Blink engine inside `/opt/chromeroot`, CDP control, working Wi-Fi/TLS/NTP, and an ALSA path; the browser can open YouTube web pages. A QEAPP `.qeapp` cannot be the client: ABI v6/v7 has no socket/HTTP/DNS/exec. A native yt-dlp/ffmpeg/mpv client is not viable on this image (no Python/Node/yt-dlp/mpv/ffmpeg CLI; 64 MiB boot cap; no hardware video decode/GPU; no Widevine; speaker audio unverified).

The practical client is a **native OS app tile that launches a dedicated YouTube mode of the existing Chromium-backed browser**: full-screen YouTube mobile web, native app chrome, no browser address/tab bar. This is a web client, not a stream extractor; it uses YouTube’s own frontend and playback.

## Phase 0 — playback gate (do first)

On the running device, before changing code, use the existing browser to open `https://m.youtube.com/` and play a real watch page. Verify:

- `document.querySelector('video')` reports `readyState`, `currentTime`, `videoWidth`, `videoHeight`;
- `state.txt` shows `screen=page` and the watch URL;
- `/proc/asound/card0/pcm0p/sub0/status` is `RUNNING` (wired headphones);
- `frame.ppm` changes between two captures; record CPU/RSS and 360p/720p behavior.

If video playback fails, stop and report the exact codec/performance blocker; do not build a fake player. Browse/search can still ship as a web app, but video will be marked blocked.

## Phase 1 — build the YouTube app mode

Rust browser (`tools/browser-rs/crates/nova-browser/`):

- `main.rs`: read `NOVA_APP_MODE=youtube` and `NOVA_URL`; set app mode; start one fixed tab; keep back/home/suspend.
- `app.rs`: add app-mode state/start URL; use the fixed URL instead of the saved browser session; skip session writes; set the initial tab URL; keep Chromium profile/cookies shared.
- `views.rs`: replace the browser toolbar with a compact native bottom bar (Back, Home, Reload) while the page keeps the existing 2100 px content area; status bar stays. Hide tabs/omnibox/overlays in this mode.
- `main.rs` render/tap: bottom bar hit tests, page taps/scrolling, keyboard input, debug `state`/`want_frame`.
- No `browser-engine` viewport change is needed: content remains 1080×2100, native bar fills the old toolbar space at the bottom.

OS integration:

- Add `/rootfs-overlay/usr/bin/nova-youtube`:
  `exec env NOVA_URL=https://m.youtube.com/ NOVA_APP_MODE=youtube /usr/bin/nova-browser`.
- Add a built-in “YouTube” tile in `tools/shell/shell_core.c` with launch mapping to `/usr/bin/nova-youtube`.
- `tools/shell/shell_icons.c` already maps YouTube to the `video` glyph; add a red tint in `tools/shell-vq/screens_chrome.c`.
- Keep the normal Browser unchanged; no QEAPP package, no yt-dlp, no new decoder.

Build/deploy:

- `sh tools/browser-rs/scripts/build.sh`
- `bash tools/build-ui.sh` (shell/browser)
- `bash build/make_rootfs.sh` and `bash build/build_boot.sh`
- Deploy/test without flashing where possible via SSH; final boot image for the user to flash.

Phase 2, only after Phase 1 works: native catalog/search (Invidious/Piped/Data API) with thumbnails and “open in YouTube” handoff. It is not part of this build because it needs an API key or a reliable instance and adds HTTPS/JSON/thumbnail dependencies.

## Verification

- Rust build + shell build.
- Device: launch the YouTube tile; assert app appears, URL is `m.youtube.com`, browser chrome is absent, native bottom bar responds to Back/Home/Reload.
- Play `https://m.youtube.com/watch?v=jNQXAC9IVRw`; query `<video>` state; capture two frames and compare hashes; check audio PCM with wired headphones; record CPU/RSS; test 360p and 720p.
- Suspend/resume and back-to-shell; relaunch and confirm fixed start URL.
- Rebuild rootfs/boot image; report hash. Do not flash automatically.

## Limitations to report honestly

- Chromium web client, not a native YouTube API/extractor; no download/offline, no Widevine, no DRM.
- No GPU/hardware decode: 1080p may be unusable; target 360p/720p.
- Audio: wired headphones verified; speaker/TAS2563 and Bluetooth are not reliable.
- Wi-Fi WPA2/open only; RNDIS alone has no Internet.
- If Phase 0 fails, video is blocked; the app will not pretend otherwise.
- No commit/push unless requested.