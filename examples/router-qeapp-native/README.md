# NAT Router QEAPP (ABI v9)

Rust `no_std` QEAPP controller for the OS-native `nova-router` daemon on
NovaLinux/LinuxViolet. It ports the management surface of
[`martin-ger/esp32_nat_router`](https://github.com/martin-ger/esp32_nat_router)
to the phone hardware:

- upstream: `wlan0` Wi-Fi STA (existing `wpa_supplicant` link);
- downstream: `usb0` USB RNDIS gadget (`192.168.42.1/24`, BusyBox `udhcpd`);
- NAT/forwarding: Linux `iptables-legacy` + `ip_forward` in `nova-router`;
- this QEAPP reads status and sends `START`/`STOP` over ABI v9 outbound TCP
  to `127.0.0.1:8099`.

> ABI v9 sandbox: a `.qeapp` has only outbound TCP/UDP and no interface,
> netfilter, DHCP or listening-socket API, so it cannot perform NAT itself.
> The native daemon does the routing; this app is its touch UI.

## Files

| File | Purpose |
|---|---|
| `manifest.json` | ABI 9, `ui.display`, `input.receive`, `net.internet` |
| `src/main.rs` | UI + non-blocking socket state machine (`on_tick`) |
| `assets/icon.rgba` | 64×64 BGRA app icon |
| `sdk/rust/` | vendored `qeapp-sdk` with `ApiV9` |

## Build

```powershell
$QEAF = "D:\desktop-webapps\VQEAFEngine\.venv\Scripts\python.exe"
$SDK  = "D:\desktop-webapps\VQEAFEngine\sdk\cli\qeaf.py"
& $QEAF $SDK build . --config release
& $QEAF $SDK validate build\releases\router-qeapp.qeapp
& $QEAF $SDK build . --config release --target x86_64
& $QEAF $SDK simulate build\releases\router-qeapp-x86_64.qeapp --device violet --screenshot preview.png
```

## Runtime requirement

The OS image must include `/usr/bin/nova-router` (started by `/init` as
`nova-router daemon`) and `/usr/sbin/iptables-legacy`. The app displays
`OFFLINE` if the daemon is not reachable. Full architecture, protocol and
hardware limitations (no Wi-Fi SoftAP yet) are documented in
`D:/os-system/LinuxViolet/docs/nat-router.md`.
