# ABI v8 OS services probe

Minimal native QEAPP exercising the ABI v8 OS services end to end on the
LinuxViolet runtime:

- shared clipboard: four kinds, dedup-to-front, peek filtering, invalid paths;
- system keyboard contract: headless host must reject `qeaf_ime_request`
  with `-1` (no fake keyboard is drawn);
- system font scale: `qeaf_font_scale_percent()` returns 85..150.

The interactive keyboard overlay (drawing, touch routing, clipboard toolbar)
lives in LinuxViolet `tools/qeaf/src/qeaf_host.c` and is verified on the
device / with the non-headless runtime. See `docs/OS_SERVICES.md` and
`docs/KEYBOARD.md` for the app API.

## Run (Linux/WSL host)

The project manifest targets the phone (arm64). This host procedure builds an
x86_64 module explicitly for `qeaf-run-host`; the phone package is built with
`qeaf.py build examples\abi8-os-services-qeapp-native --target arm64`.

Use an isolated clipboard store so the host's real history is untouched:

```bash
cd /mnt/d/os-system/LinuxViolet/tools/qeaf
python3 make-qen.py \
  /mnt/d/desktop-webapps/VQEAFEngine/examples/abi8-os-services-qeapp-native/src \
  /tmp/abi8/native/x86_64/app.qen --abi 8 --arch x86_64
python3 - <<'EOF'
import json
m = {"format":"qeapp","format_version":2,"abi_version":8,"runtime":"native",
     "id":"org.vqeaf.abi8-probe","name":"VQEAF ABI v8 Probe","version":"1.0.0",
     "entry":"native/x86_64/app.qen","icon":"assets/icon.rgba",
     "architecture":["x86_64"],
     "permissions":["ui.display","input.receive","storage.read","storage.write.app"]}
open("/tmp/abi8/manifest.json","w").write(json.dumps(m, indent=2))
EOF
NOVA_STATE_DIR=/tmp/abi8-state QEAF_HEADLESS=1 ./qeaf-run-host /tmp/abi8
```

Expected lines:

```text
[app] V8-CREATE abi=8 font=100
[app] V8-CLIP-EMPTY 0
[app] V8-CLIP-COUNT0 0
[app] V8-CLIP-DEDUP 0
[app] V8-CLIP-COUNT 2
[app] V8-CLIP-URI-SET 0
[app] V8-CLIP-COUNT3 3
[app] V8-CLIP-PEEK-TEXT 1 first entry
[app] V8-CLIP-PEEK-URI 4 https://example.com/page
[app] V8-CLIP-PEEK-ANY 4 https://example.com/page
[app] V8-IME-HEADLESS -1
[app] V8-START 1
[app] V8-STOP 1
```

`V8-CLIP-COUNT` is 2 after adding two texts and re-adding the first (dedup);
`V8-CLIP-COUNT3` is 3 after adding the URI. `qeaf-sim.exe` is ABI v6
and cannot load this package; use `qeaf-run-host` or the phone.
