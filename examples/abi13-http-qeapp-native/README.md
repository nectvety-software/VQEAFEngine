# ABI v13 probe — HTTP/HTTPS + REST + gRPC

Acceptance sample for the host-brokered network service in ABI v13
(`qeaf_web.h`, `qeaf_rest.h`, `qeaf_grpc.h`), the QEAF equivalent of OkHttp,
HttpURLConnection, Retrofit and a gRPC unary client.

Build for the Windows host port and run it headless against a loopback HTTP
server on `127.0.0.1:47830` that serves `/hello` with body `hello-abi13`:

```bash
.venv/Scripts/python.exe sdk/cli/qeaf.py build examples/abi13-http-qeapp-native --target x86_64
unzip -o examples/abi13-http-qeapp-native/build/releases/vqeaf-abi13-probe.vqg -d "$TEMP/abi13"
QEAF_HEADLESS=1 QEAF_TEST_TICKS=50 sdk/simulator/win32/build/qeaf-run-host.exe "$TEMP/abi13"
```

Expected log lines: `V13-GET 200 hello-abi13`, `V13-HEADER 10 text/plain`,
`V13-REST 200`, `V13-BADURL -3`, `V13-REFUSED -7`, `V13-GRPC-HTTP -3`,
`V13-GRPC-NET -7`. Remove `net.internet` from `manifest.json`: every call
returns `-2`.

See `docs/ABI_V13.md` for the full contract.
