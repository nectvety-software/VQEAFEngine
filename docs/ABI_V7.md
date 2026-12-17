# ABI v7 — timer, app storage and helper libraries

QEAF native ABI v7 is an additive revision of the v6 table. The v6 table and
the `.qen`/`.qeapp` container formats are unchanged.

## 1. Table layout

`qeaf_app_api_v7` keeps the **15 v6 fields byte-identical** and appends:

```text
write_file(path, data, size)       int32, app-private storage
list_dir(path, buffer, capacity)   int32, newline-separated names
remove_file(path)                  int32, app-private storage
now_ms()                           uint64 monotonic milliseconds
```

The storage fields keep the order of the earlier draft; `now_ms` is last.
`qeaf_api_supports_v7()` checks both `size` and `abi_version`, so a host that
advertises 7 with a v6-sized table is rejected.

The runtime passes **two tables**:

| Module ABI | Table passed to `create()` |
| --- | --- |
| 2–6 | frozen v6 table (`abi_version = 6`) |
| 7 | v7 table (`abi_version = 7`) |

This is required because existing v6 modules check `abi_version == 6` in their
`create()`. Never pass the v7 table to a v6 module. A v7 module must import
`qeaf_app_api_v7` and declare `min_api == 7`.

## 2. Timer

A v7 module may export:

```c
int on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms);
```

The LinuxViolet `qeaf-run` loop calls it at roughly 16 ms while the app is
running. `now_ms` is monotonic; `dt_ms` is the elapsed time since the previous
tick, clamped to avoid a catch-up spiral. Missed periods are coalesced into one
callback, not replayed. Returning non-zero is reserved for a future stop
request; current runtimes ignore it.

`qeaf_time.h` provides:

- `qeaf_time_available(api)` / `qeaf_time_now_ms(api)`;
- `qeaf_time_clock_t` + `qeaf_time_dt()` for input-driven or tick-driven code;
- `qeaf_time_steps_t` + `qeaf_time_steps_add()` for fixed 16 ms simulation
  steps with a catch-up clamp.

`qeaf_game.h` remains dt-driven; the same physics/animation code can be called
from `on_tick` or from a v6 input-driven loop.

## 3. App-private storage

`write_file`, `list_dir` and `remove_file` take paths **relative to the app data
directory**:

```text
<app-dir>/data/<path>
```

The package root is never writable, so an app cannot overwrite `manifest.json`,
`run.sh`, `app.conf` or its module. `qeaf-install` preserves `data/` when
reinstalling an app.

- write/remove require `storage.write.app`;
- list/read require `storage.read`;
- `read_file("data/foo")` reads the v7 data file; ordinary `read_file("assets/...")` still reads package assets;
- path components `.`/`..`, absolute paths, backslashes and symlink escapes are
  rejected; writes are capped at 1 MiB and staged with a temporary file then
  renamed;
- `list_dir` writes newline-separated names, directories with a trailing `/`,
  and truncates to the caller's capacity;
- direct `.qeapp`/`.vqea` runs use temporary storage. Persistent storage is for
  installed apps under `/opt/apps/<id>/data`.

`qeaf_storage.h` wraps this surface:

```c
qeaf_storage_write(api, "best.txt", data, size);
qeaf_storage_write_text(api, "best.txt", "42");
qeaf_storage_read_text(api, "best.txt", buffer, sizeof(buffer), &len);
qeaf_storage_list(api, "", names, sizeof(names));
qeaf_storage_remove(api, "best.txt");
```

## 4. Helpers and sample

- `framework/application_api/qeaf_time.h`
- `framework/application_api/qeaf_storage.h`
- `examples/abi7-timer-storage-qeapp-native/` — timer + write/read/list +
  traversal rejection; built for arm64 and x86_64 and run on
  LinuxViolet `qeaf-run-host`.

## 5. Runtime availability

| Runtime | ABI v6 | ABI v7 | ABI v8 | ABI v9 |
| --- | --- | --- | --- | --- |
| LinuxViolet `qeaf-run` (host and device) | yes | yes | yes | yes |
| `qeaf-sim.exe` (ABI v2..v9, built from `sdk/simulator/win32`) | yes | yes | yes | yes |

`qeaf-sim.exe` is now built from the Windows port of the host runtime in
`sdk/simulator/win32/` (sources `qeaf_host.c`, `qeaf_sim.c`, ...), so it selects
the v6..v9 table from the module's `abi_version`; `qeaf simulate` rebuilds it
with zig when the binary is missing or older than the sources and raises the
module arena bound to 8 MiB (`sdk/tools/sim_arena_bound.py`). v7 packages run
headless on the simulator (see `examples/abi7-timer-storage-qeapp-native`);
arm64 modules still run on LinuxViolet `qeaf-run-host` or the device.

Audio, network, GPU, UI widgets and launcher badges are **not** part of v7.
