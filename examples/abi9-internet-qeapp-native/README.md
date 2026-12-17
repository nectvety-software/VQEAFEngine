# ABI v9 internet connectivity probe

Minimal native QEAPP exercising the ABI v9 host-brokered network surface end
to end on the LinuxViolet runtime:

- manifest `abi_version: 9`, import `qeaf_app_api_v9`, permission
  `net.internet`;
- `qeaf_net_resolve`: dotted IPv4 literal and `localhost`, bad arguments;
- `qeaf_net_open` / `qeaf_net_state` / `qeaf_net_send` / `qeaf_net_recv` /
  `qeaf_net_close` non-blocking TCP round trip against a loopback echo server;
- TCP connect to a closed loopback port reports `QEAF_NET_ERR_REFUSED (-7)`;
- eight sockets open at once, the ninth reports `QEAF_NET_ERR_LIMIT (-4)`;
- without `net.internet` every network call reports `QEAF_NET_ERR_PERM (-2)`.

The module itself has no libc and no syscall: every call goes through the host
table. See `docs/ABI_V9.md` and `framework/application_api/qeaf_net.h`.

## Build

```bat
.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\abi9-internet-qeapp-native --target arm64 --config release
.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\abi9-internet-qeapp-native --target x86_64 --config release
```

Outputs:

```text
build/releases/vqeaf-abi9-probe.qeapp          # arm64 (device)
build/releases/vqeaf-abi9-probe-x86_64.qeapp   # LinuxViolet host
```

## Run (Linux/WSL host)

`qeaf-sim.exe` is ABI v6 and refuses this package with a clear message. Start
a loopback echo server on 47819 and a hold listener on 47818, then run the
probe on LinuxViolet `qeaf-run-host`:

```bash
cd /mnt/d/os-system/LinuxViolet/tools/qeaf
python3 - <<'PY' &
import socket
echo = socket.socket()
echo.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
echo.bind(("127.0.0.1", 47819)); echo.listen(1)
hold = socket.socket()
hold.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
hold.bind(("127.0.0.1", 47818)); hold.listen(16)
conn, _ = echo.accept()
conn.sendall(b"pong:" + conn.recv(64))
conn.close(); echo.close(); hold.close()
PY
sleep 0.3
QEAF_HEADLESS=1 ./qeaf-run-host /mnt/d/desktop-webapps/VQEAFEngine/examples/abi9-internet-qeapp-native/build/releases/vqeaf-abi9-probe-x86_64.qeapp
```

Expected lines:

```text
[app] V9-CREATE abi=9
[app] V9-RESOLVE 9 127.0.0.1
[app] V9-RESOLVE-LOCALHOST 9 127.0.0.1
[app] V9-RESOLVE-EMPTY -3
[app] V9-RESOLVE-SMALL -3
[app] V9-OPEN-BADPORT -3
[app] V9-OPEN-BADKIND -3
[app] V9-BAD-STATE -3
[app] V9-BAD-CLOSE -3
[app] V9-CONNECT-REFUSED -7
[app] V9-CLOSE-REFUSED 0
[app] V9-SEND 4
[app] V9-ECHO 9 pong:ping
[app] V9-CLOSE 0
[app] V9-LIMIT-OPENED 8
[app] V9-LIMIT -4
[app] V9-START 1
[app] V9-STOP 1
```

Without the echo server the `V9-ECHO` line reports a negative error instead;
every other line is unchanged. Without `net.internet` in the manifest the
probe logs `V9-RESOLVE -2` and `V9-OPEN -2` and skips the socket checks.

LinuxViolet `tools/qeaf/test-host.sh` runs both the granted and denied cases
and prints `ABI9_OK` / `ABI9_PERMISSION_OK`.
