# ABI v7 timer + storage probe

Minimal native QEAPP that exercises the new ABI v7 surface end to end:

- manifest `abi_version: 7`, import `qeaf_app_api_v7`;
- `on_tick(handle, now_ms, dt_ms)` from the LinuxViolet runtime;
- `qeaf_time.h` fixed-step accumulator;
- `qeaf_storage.h` write/read/list and a rejected `../escape` path.

It is deliberately not a game. Flappy Bird remains ABI v6 so it can still run
on the prebuilt ABI v6 `qeaf-sim.exe`; this probe is the v7 acceptance fixture.

## Build

```bat
.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\abi7-timer-storage-qeapp-native --target arm64 --config release
.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\abi7-timer-storage-qeapp-native --target x86_64 --config release
```

Outputs:

```text
build/releases/vqeaf-abi7-probe.qeapp          # arm64
build/releases/vqeaf-abi7-probe-x86_64.qeapp   # LinuxViolet host
```

## Run

`qeaf-sim.exe` is ABI v6 and its source tree is absent, so it refuses this
package with a clear message. Use LinuxViolet `qeaf-run-host` under WSL:

```bash
cd /mnt/d/os-system/LinuxViolet/tools/qeaf
QEAF_HEADLESS=1 QEAF_TEST_TICKS=5 QEAF_TICK_MS=16 \
QEAF_APP_DATA=/tmp/qeaf-v7-data QEAF_SNAPSHOT=/tmp/qeaf-v7.ppm \
./qeaf-run-host /mnt/d/desktop-webapps/VQEAFEngine/examples/abi7-timer-storage-qeapp-native/build/releases/vqeaf-abi7-probe-x86_64.qeapp
```

Expected log includes:

```text
V7-CREATE abi=7
V7-START timer=1
V7-START storage=1
V7-WRITE=7
V7-READ v7-tick
V7-TRAVERSAL=-1
V7-TICK 5 dt=16
V7-STOP ticks=5
```

`tick.txt` is written under `QEAF_APP_DATA` (on a device, under
`/opt/apps/<id>/data`). The traversal attempt must remain `-1`.

## Test

```bat
.venv\Scripts\python.exe -m unittest examples\abi7-timer-storage-qeapp-native\tests\test_project.py -v
```

The host half skips if WSL or a rebuilt `qeaf-run-host` is unavailable.

## Limits

- ABI v7 does not add audio, network, GPU or launcher badges.
- `qeaf-sim` remains v6 until its missing C sources are restored.
- Data under `/opt/apps/<id>/data` is preserved across `qeaf-install`, but
  direct `.qeapp`/`.vqea` runs use temporary storage.
