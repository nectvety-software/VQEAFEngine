# NovaLinux OS UI component libraries (`.vqe`)

This directory holds the canonical `.vqe` packages for the NovaLinux OS UI
component libraries.  They are built from the LinuxViolet OS sources in
`D:\os-system\LinuxViolet\tools\ui-kit` by
`tools/vqe-os/vqe_os.py pack` and copied here so VQEAFEngine's
`dist/vqe/` catalog and bundle ship the exact same component versions that run
on the device.

| Package | id | Contents |
|---|---|---|
| `novalinux-clipboard-0.1.0.vqe` | `org.novalinux.clipboard` | OS-wide persistent clipboard (`nova-clipboard.h/.c`) |
| `novalinux-gesture-0.1.0.vqe` | `org.novalinux.gesture` | Rotation-aware navigation gestures (`nova-gesture.h/.c`) |
| `novalinux-volume-0.1.0.vqe` | `org.novalinux.volume` | Shared central 4-stream audio volume state, event seq, routing, mute/DND and mixer apply (`nova-volume.h/.c`) |
| `novalinux-alert-0.1.0.vqe` | `org.novalinux.alert` | Independent ringtone/notification and alarm playback: built-in tone WAV or WAV/MP3 through dedicated ALSA PCMs (`ring`/`alarm` + `RingMaster`/`AlarmMaster`), loop/DND checks, central ring/alarm volume control (`nova-alert.h/.c`) |
| `novalinux-media-volume-0.1.0.vqe` | `org.novalinux.media-volume` | Dedicated Media (music/video) volume: central Media level/active marker and live ramped S16 PCM gain through PCM `mediaplay` (`nova-media-volume.h/.c`) |
| `novalinux-ui-0.1.0.vqe` | `org.novalinux.ui` | DRM/KMS + evdev UI core (`nova-ui.h/.c`) |
| `novalinux-statusbar-0.1.0.vqe` | `org.novalinux.statusbar` | Shared status bar, battery percentage/OCV and Material Icons glyph/colors (`nova-status.h/.c`) |
| `novalinux-keyboard-0.1.0.vqe` | `org.novalinux.keyboard` | One OS keyboard + Telex + clipboard panel (`nova-kb.h/.c`) |
| `novalinux-osui-0.1.0.vqe` | `org.novalinux.osui` | Bundle of the eight components above |

Every package follows VQE format 1 (`manifest.vqe.json`, `checksums.sha256`,
`include/`, `src/`, `lib/*.a`, `docs/`) and is verified with
`sdk/tools/vqe.py verify`.  `lib/*.a` are arm64 (`aarch64-linux-gnu`) static
archives built from the same canonical sources; each package also ships the C
header, C source and documentation.

## Synchronisation

On the LinuxViolet host:

```bash
python3 -I tools/vqe-os/vqe_os.py pack --out out/vqe
python3 -I tools/vqe-os/vqe_os.py verify out/vqe/*.vqe
cp out/vqe/*.vqe out/vqe/SHA256SUMS.txt \
   /mnt/d/desktop-webapps/VQEAFEngine/libs/novalinux-osui/vqe/
```

`python sdk/tools/vqe.py pack` in VQEAFEngine copies the packages from
`libs/novalinux-osui/vqe/` into `dist/vqe/`, adds them to the
`org.vqeafengine` library bundle, and records them in `SHA256SUMS.txt`.  The
Windows QEAF simulator headers/sources under `sdk/simulator/win32/` are kept in
sync from the same canonical files (`nova_status.h`, `nova-ui.h`,
`nova-volume.h`, `nova-alert.h`, `nova-media-volume.h`, `nova-kb.h/.c`, `nova-clipboard.h`); see `sdk/simulator/win32/PORTING.md`.

## Consuming

```bash
python sdk/cli/qeaf.py vqe resolve \
  dist/vqe/novalinux-osui-0.1.0.vqe build/novalinux-osui --repo dist/vqe
```

The resolved tree provides `include/`, `lib/libnova-*.a` and
`vqe-resolve.json` (link order: statusbar, media-volume, keyboard, ui, gesture, clipboard, alert, volume).
C consumers compile with `-I build/novalinux-osui/include` and link the
archives (or use `-Wl,--start-group ... -Wl,--end-group`); QEAF apps on the
device get the same components through the runtime ABI v8 (`qeaf_ime_*`,
`qeaf_clip_*`) and the host-drawn status bar.
