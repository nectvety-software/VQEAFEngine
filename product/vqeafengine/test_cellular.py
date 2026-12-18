"""C11/Rust parity tests for the cellular network model.

`framework/application_api/qeaf_cellular.h` and
`libs/cellular/rust/cellular.rs` implement the same portable model of the
3GPP carrier-lab concepts (https://3gpp.cyyself.name/): PLMN and the ePDG
FQDN, SIM/eSIM state, registration, packet data, IMS/Wi-Fi Calling, calls,
SMS, handover and airplane mode.

`cellular_probe/probe.c` and `cellular_probe/harness.rs` drive the same
scenario and print a trace; the traces must match line by line. The C probe
also covers C-only text fields (APN names, eSIM profiles, dialled number),
prefixed `c-only ` because the Rust reference keeps the state machine only.

What is covered:
  * the header compiles freestanding for x86_64 and aarch64 with -Werror;
  * the Rust reference compiles with rustc -D warnings and stays no_std;
  * both implementations agree on PLMN text/digits/FQDN, names, signal bars
    and every state transition in the scenario;
  * the C-only lines assert the text-field behaviour.
"""
from __future__ import annotations

import importlib.util
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
API = REPO / "framework" / "application_api"
HEADER = API / "qeaf_cellular.h"
CELL_RS = REPO / "libs" / "cellular" / "rust" / "cellular.rs"
PROBE_DIR = Path(__file__).resolve().parent / "cellular_probe"
PROBE_C = PROBE_DIR / "probe.c"
HARNESS = PROBE_DIR / "harness.rs"
TOOL = REPO / "sdk" / "tools" / "vqe.py"


def _load_vqe():
    spec = importlib.util.spec_from_file_location("vqe_cellular_tool", TOOL)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


vqe = _load_vqe()


def _zig():
    try:
        return vqe.find_zig()
    except ValueError:
        return None


def _rustc():
    found = shutil.which("rustc")
    if found:
        return found
    cargo = Path.home() / ".cargo" / "bin" / ("rustc.exe" if sys.platform == "win32" else "rustc")
    if cargo.is_file():
        return str(cargo)
    return None


def _run(cmd, what):
    proc = subprocess.run(cmd, capture_output=True, text=True, errors="replace",
                          timeout=180)
    if proc.returncode != 0:
        raise AssertionError("%s failed (rc=%d)\ncmd: %s\nstdout:\n%s\nstderr:\n%s"
                             % (what, proc.returncode, " ".join(cmd),
                                proc.stdout, proc.stderr.strip()))
    return proc


class CellularSourceTests(unittest.TestCase):
    def test_header_is_header_only_c11(self):
        text = HEADER.read_text(encoding="utf-8")
        self.assertIn("#ifndef VQEAF_QEAF_CELLULAR_H", text)
        self.assertIn("static inline", text)
        self.assertIn("qeaf_cell_epdg_fqdn", text)
        self.assertIn("QEAF_CELL_TEST_MCC", text)
        self.assertNotRegex(text, r"(?m)^\s*extern\s+\w.*\(")
        for banned in ("<stdio.h>", "<stdlib.h>", "<string.h>", "malloc(",
                       "printf(", "float ", "double "):
            self.assertNotIn(banned, text)

    def test_rust_is_no_std_without_panics(self):
        text = CELL_RS.read_text(encoding="utf-8")
        self.assertNotRegex(text, r"(?m)^\s*(?:use|extern crate)\s+std\b")
        self.assertNotRegex(text, r"(?m)^\s*(?:use|extern crate)\s+alloc\b")
        self.assertNotRegex(text, r"\bpanic!\s*\(")
        self.assertNotRegex(text, r"\.expect\s*\(")
        self.assertNotIn(".unwrap(", text)
        self.assertNotIn("f32", text)
        self.assertNotIn("f64", text)
        self.assertIn("pub struct Modem", text)
        self.assertIn("pub struct Plmn", text)

    def test_c_and_rust_share_names(self):
        header = HEADER.read_text(encoding="utf-8")
        rust = CELL_RS.read_text(encoding="utf-8")
        for name in ("REG_HOME", "REG_ROAMING", "SIM_READY", "DATA_CONNECTED",
                     "IMS_REGISTERED", "CALL_ACTIVE", "RAT_LTE", "RAT_NR"):
            self.assertIn("QEAF_CELL_" + name, header)
            self.assertIn("pub const " + name, rust)


_TRACES = {}


def _c_trace():
    if "c" not in _TRACES:
        with tempfile.TemporaryDirectory(prefix="cellular-c-") as tmpname:
            tmp = Path(tmpname)
            exe = tmp / ("probe.exe" if sys.platform == "win32" else "probe")
            cmd = [_zig(), "cc", "-std=c11", "-Wall", "-Wextra", "-Werror"]
            if sys.platform == "win32":
                cmd += ["-target", "x86_64-windows-gnu"]
            cmd += ["-I", str(API), str(PROBE_C), "-o", str(exe)]
            _run(cmd, "zig cc probe.c")
            _TRACES["c"] = _run([str(exe)], "run C probe").stdout
    return _TRACES["c"]


def _rust_trace():
    if "rust" not in _TRACES:
        with tempfile.TemporaryDirectory(prefix="cellular-rs-") as tmpname:
            tmp = Path(tmpname)
            shutil.copyfile(CELL_RS, tmp / "cellular.rs")
            shutil.copyfile(HARNESS, tmp / "main.rs")
            exe = tmp / ("rust_probe.exe" if sys.platform == "win32" else "rust_probe")
            cmd = [_rustc(), "--edition", "2021", "-O", "-D", "warnings",
                   str(tmp / "main.rs"), "-o", str(exe)]
            _run(cmd, "rustc harness.rs")
            _TRACES["rust"] = _run([str(exe)], "run Rust harness").stdout
    return _TRACES["rust"]


class CellularTraceTests(unittest.TestCase):
    def test_c_and_rust_traces_are_identical(self):
        c_lines = _c_trace().splitlines()
        rust_lines = _rust_trace().splitlines()
        shared = [line for line in c_lines if not line.startswith("c-only ")]
        self.assertEqual(shared, rust_lines)
        self.assertEqual(c_lines[-1], "ALL PASS")

    def test_c_only_text_fields(self):
        c_lines = _c_trace().splitlines()
        c_only = [line for line in c_lines if line.startswith("c-only ")]
        self.assertEqual(c_only, [
            "c-only dial number=123",
            "c-only esim ok=1 smdp=smdp.example.com matching=MATCH-42 "
            "profile=0 state=2 sim=ready",
            "c-only apn0=internet/internet apn1=ims/ims",
        ])

    def test_header_compiles_freestanding_for_both_targets(self):
        probe_source = ('#include "qeaf_cellular.h"\n'
                        'int probe(void) {\n'
                        '    qeaf_cell_modem_t m;\n'
                        '    qeaf_cell_init(&m, 1, 1, 2);\n'
                        '    return (int)m.reg;\n'
                        '}\n')
        with tempfile.TemporaryDirectory(prefix="cellular-fs-") as tmpname:
            tmp = Path(tmpname)
            probe = tmp / "probe.c"
            probe.write_text(probe_source, encoding="utf-8")
            for target, extra in (("x86_64-linux-gnu", []),
                                  ("aarch64-linux-musl", ["-mstrict-align"])):
                with self.subTest(target=target):
                    obj = tmp / (target + ".o")
                    proc = subprocess.run(
                        [_zig(), "cc", "-target", target, "-fPIC",
                         "-ffreestanding", "-fno-stack-protector",
                         "-fno-jump-tables", "-O2", "-std=c11", "-Wall",
                         "-Wextra", "-Werror"] + extra +
                        ["-I", str(API), "-c", str(probe), "-o", str(obj)],
                        capture_output=True, text=True, errors="replace",
                        timeout=180)
                    self.assertEqual(
                        proc.returncode, 0,
                        "freestanding compile failed for %s:\n%s"
                        % (target, (proc.stderr or proc.stdout)[:2000]))


if __name__ == "__main__":
    unittest.main()
