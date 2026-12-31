# ABI v14 probe — Bluetooth scan + RFCOMM

Acceptance sample for the host-brokered Bluetooth service in ABI v14
(`qeaf_bluetooth.h`), the QEAF equivalent of BluetoothAdapter and
BluetoothSocket.

Build for the Windows host port and run it headless:

```bash
.venv/Scripts/python.exe sdk/cli/qeaf.py build examples/abi14-bluetooth-qeapp-native --target x86_64
unzip -o examples/abi14-bluetooth-qeapp-native/build/releases/vqeaf-abi14-probe.vqg -d "$TEMP/abi14"
QEAF_HEADLESS=1 QEAF_TEST_TICKS=50 sdk/simulator/win32/build/qeaf-run-host.exe "$TEMP/abi14"
```

On a machine without a Bluetooth radio: `V14-SCAN -8`, `V14-INFO` reports
`Bluetooth adapter unavailable`, bad MAC/channel/handle return `-3`. Remove
`bt.use` from `manifest.json`: every call returns `-2`.

See `docs/ABI_V14.md` for the full contract.
