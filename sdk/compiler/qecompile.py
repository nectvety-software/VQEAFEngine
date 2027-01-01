import argparse
import importlib.util
import json
import os
import re
import subprocess
from pathlib import Path, PurePosixPath
import sys
import tempfile
import zipfile

# The CLI prints the output path, which can contain Vietnamese characters
# ("...\VQEAF Projects\Xếp Hình 4x4"). Without this, a cp1252 console makes the
# build fail on UnicodeEncodeError after the package was already written.
for _stream in (sys.stdout, sys.stderr):
    if hasattr(_stream, "reconfigure"):
        _stream.reconfigure(encoding="utf-8", errors="replace")


QEAPP_HARD_CEILING = 4 * 1024 * 1024 * 1024



def split_cflags(raw):
    """Split VQEAF_CFLAGS keeping quotes on -DMACRO="string" tokens.

    shlex would strip the quotes from -DSTORE_NET_HOST="192.168.1.20", which
    changes the C preprocessor value to invalid numeric tokens. Backslash
    escapes before quotes are also removed so both common shell spellings work.
    """
    tokens = []
    cur = []
    quote = None
    i = 0
    while i < len(raw):
        c = raw[i]
        if c == "\\" and i + 1 < len(raw) and raw[i + 1] in ("\"", "'"):
            cur.append(raw[i + 1])
            i += 2
            continue
        if quote is not None:
            if c == quote:
                quote = None
            cur.append(c)
        elif c in ("\"", "'"):
            quote = c
            cur.append(c)
        elif c.isspace():
            if cur:
                tokens.append("".join(cur))
                cur = []
        else:
            cur.append(c)
        i += 1
    if cur:
        tokens.append("".join(cur))
    out = []
    for tok in tokens:
        if tok.startswith("-D") and "=" in tok:
            head, _, val = tok.partition("=")
            if len(val) >= 2 and val[0] == "'" and val[-1] == "'":
                tok = head + '="' + val[1:-1] + '"'
        out.append(tok)
    return out

def _env_ceiling(name, default, hard=QEAPP_HARD_CEILING):
    """A build ceiling from the environment; 0 means "no ceiling".

    Both package ceilings default to ``QEAPP_HARD_CEILING`` (the 4 GiB
    zip-bomb guard), so a development build is not limited by size or entry
    count. Set VQEAF_QEAPP_MAX_BYTES / VQEAF_QEAPP_MAX_ENTRIES to impose a
    smaller budget.
    """
    raw = os.environ.get(name, "").strip()
    if not raw:
        return default
    try:
        value = int(raw, 10)
    except ValueError:
        raise ValueError("%s must be an integer, got %r" % (name, raw))
    if value < 0:
        raise ValueError("%s must be zero or positive, got %d" % (name, value))
    return hard if value == 0 else min(value, hard)



def project_file(project, name):
    path = PurePosixPath(name)
    if path.is_absolute() or ".." in path.parts or "\\" in name or ":" in name:
        raise ValueError(f"Unsafe project path: {name}")
    file = (project / name).resolve()
    if not file.is_relative_to(project) or not file.is_file():
        raise ValueError(f"Missing or external project file: {name}")
    return file


KNOWN_LIBRARIES = ("vqgraphies", "vqeaf-pixelfx")


def validate_packaging(config):
    if not isinstance(config, dict):
        raise ValueError("Packaging config must be an object")
    if config.get("format") != "qeapp-packaging" or type(config.get("format_version")) is not int or config["format_version"] != 1:
        raise ValueError("Packaging config must use qeapp-packaging format version 1")
    name = config.get("name")
    if not isinstance(name, str) or len(name) > 64 or not re.fullmatch(r"[a-z0-9]+(?:[-_][a-z0-9]+)*", name):
        raise ValueError("Package name must use lowercase letters, digits, hyphens or underscores, at most 64 characters, without extension")
    if name in {"con", "prn", "aux", "nul"} or re.fullmatch(r"(?:com|lpt)[1-9]", name):
        raise ValueError("Package name is reserved on Windows")
    libraries = config.get("libraries")
    if libraries is not None:
        if not isinstance(libraries, list) or any(not isinstance(x, str) for x in libraries):
            raise ValueError("libraries must be an array of library names")
        if len(set(libraries)) != len(libraries):
            raise ValueError("libraries must not contain duplicates")
        unknown = [x for x in libraries if x not in KNOWN_LIBRARIES]
        if unknown:
            raise ValueError("unknown libraries: %s (known: %s)"
                             % (", ".join(unknown), ", ".join(KNOWN_LIBRARIES)))
    if "protect" in config and not isinstance(config["protect"], bool):
        raise ValueError("protect must be a boolean (true or false)")
    return name


def load_sdk(path):
    spec = importlib.util.spec_from_file_location("qeaf_sdk", path)
    sdk = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(sdk)
    return sdk


def load_qen():
    source = Path(__file__).resolve().with_name("qen.py")
    spec = importlib.util.spec_from_file_location("qeaf_qen", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def load_qenlink():
    source = Path(__file__).resolve().with_name("qenlink.py")
    spec = importlib.util.spec_from_file_location("qeaf_qenlink", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def load_qenrust():
    source = Path(__file__).resolve().with_name("qenrust.py")
    spec = importlib.util.spec_from_file_location("qeaf_qenrust", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def load_qenseal():
    source = Path(__file__).resolve().with_name("qenseal.py")
    spec = importlib.util.spec_from_file_location("qeaf_qenseal", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def load_toolchain():
    source = Path(__file__).resolve().with_name("toolchain.py")
    spec = importlib.util.spec_from_file_location("qeaf_toolchain", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def load_vqg():
    source = Path(__file__).resolve().with_name("vqg.py")
    spec = importlib.util.spec_from_file_location("qeaf_vqg", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def find_pixelfx():
    """Resolve the bundled `libs/vqeaf-pixelfx` library (or VQEAF_PIXELFX root)."""
    env = os.environ.get("VQEAF_PIXELFX", "").strip()
    candidates = [Path(env)] if env else []
    candidates += [Path(__file__).resolve().parents[2] / "libs" / "vqeaf-pixelfx"]
    required = ("framework/application_api/qeaf_pixelfx.h",
                "framework/application_api/qeaf_pixelfx_player.h")
    for root in candidates:
        if all((root / rel).is_file() for rel in required):
            return root.resolve()
    raise ValueError("vqeaf-pixelfx not found (set VQEAF_PIXELFX or keep libs/vqeaf-pixelfx)")


def pixelfx_bake_script():
    script = find_pixelfx() / "tools" / "pixelfx" / "bake.mjs"
    if not script.is_file():
        raise ValueError("pixelfx bake script missing: %s" % script)
    return script


def find_zig():
    """Delegate to the shared resolver so every entry point agrees on the toolchain."""
    return load_toolchain().find_zig(
        hint=" Run `qeaf toolchain install` to fetch it.")


NATIVE_TARGETS = {"x86_64": "x86_64-linux-gnu", "arm64": "aarch64-linux-musl"}


def canonical_arch(name):
    """`aarch64` is the kernel spelling; the package format says `arm64`."""
    return "arm64" if str(name) == "aarch64" else str(name)


def native_compile_command(zig, arch, source, obj, project, includes=(),
                           strict=True):
    """The one place the native compile flags are written down.

    Exposed (rather than inlined into compile_native) so the regression tests
    can build a probe object with the *same* flags the real build uses. A test
    that hard-codes its own copy of `-fPIC -ffreestanding ...` proves nothing
    once the two lists drift apart.

    @p includes are extra `-I` pairs (VQGraphies headers). @p strict=False
    drops `-Wall -Wextra -Werror` and adds `-w` for third-party library
    sources, whose warning cleanliness is not the app author's build gate.
    """
    if arch not in NATIVE_TARGETS:
        raise ValueError("unsupported native architecture: %s" % arch)
    api_include = Path(__file__).resolve().parents[2] / "framework" / "application_api"
    render_include = Path(__file__).resolve().parents[2] / "framework" / "render"
    warnings = ["-Wall", "-Wextra", "-Werror"] if strict else ["-w"]
    cmd = [zig, "cc", "-target", NATIVE_TARGETS[arch], "-fPIC", "-ffreestanding",
           "-fno-stack-protector", "-fno-jump-tables", "-O2", "-std=c11"]
    cmd += warnings
    cmd += ["-I", str(api_include), "-I", str(render_include),
            "-I", str(Path(project) / "src")]
    cmd += list(includes)
    # Extra build flags, e.g. VQEAF_CFLAGS='-DSTORE_NET_HOST=\"192.168.1.20\" -DSTORE_NET_PORT=8099'
    # (used for per-build store address overrides without editing sources).
    extra_flags = os.environ.get("VQEAF_CFLAGS", "").strip()
    if extra_flags:
        cmd += split_cflags(extra_flags)
    cmd += ["-c", str(source), "-o", str(obj)]
    if arch == "arm64":
        # A QEN module has no libc and the loader maps sections with ordinary
        # alignment; aarch64 raises an alignment fault on an unaligned access.
        # Keep LLVM from merging narrow fields into wider or SIMD stores
        # (observed as a Data Abort with DFSC=0x21 inside reset_game on the
        # QEMU harness).
        cmd.insert(4, "-mstrict-align")
    return cmd


def _run_native_compile(cmd, label):
    proc = subprocess.run(cmd, capture_output=True, text=True,
                          encoding="utf-8", errors="replace")
    if proc.returncode != 0:
        raise ValueError("%s: native compile failed:\n%s"
                         % (label, proc.stderr or proc.stdout))


def compile_native(qen, project, arch, c_sources, entry, abi_version=6,
                   libraries=(), protect=False):
    """Compile freestanding PIC C sources into a real .qen module.

    @p libraries lists bundled libraries from packaging/package.json
    (`libraries`: ["vqgraphies", "vqeaf-pixelfx"]). With "vqgraphies" the
    module also links the VQGraphies engine, QEAF components, VQEABI bridge,
    default lifecycle, freestanding libc and the embedded Montserrat font;
    with "vqeaf-pixelfx" the header-only PixelFX core + `.pfx` player are on
    the include path (ABI headers mirrored in framework/application_api).
    When @p protect is true, code/rodata/data of the application are encrypted
    in-module (see qenseal.py) behind a standard QEN1 header with
    `qseal_wrap_*` lifecycle entry points.
    """
    if arch not in NATIVE_TARGETS:
        raise ValueError("unsupported native architecture: %s" % arch)
    if abi_version not in qen.SUPPORTED_ABI_VERSIONS or not 2 <= abi_version <= 14:
        raise ValueError("native abi_version must be between 2 and 14 (QEAF OS .qen modules support ABI 2..14), got %s"
                         % abi_version)
    libraries = tuple(libraries or ())
    unknown = [name for name in libraries if name not in KNOWN_LIBRARIES]
    if unknown:
        raise ValueError("unknown libraries: %s" % ", ".join(unknown))
    qenlink = load_qenlink()
    zig = find_zig()
    with tempfile.TemporaryDirectory(prefix="qencc-") as temp:
        temp_path = Path(temp)
        objects = []
        extra_includes = []
        if "vqgraphies" in libraries:
            vqg = load_vqg()
            vqg_root = vqg.find_vqgraphies()
            extra_includes = vqg.include_flags(vqg_root)
            for rel in vqg.LIBRARY_SOURCES:
                source = vqg_root / rel
                if not source.is_file():
                    raise ValueError("VQGraphies source missing: %s" % source)
                obj = temp_path / ("vqg_" + source.stem + ".o")
                cmd = native_compile_command(zig, arch, source, obj, project,
                                             includes=extra_includes,
                                             strict=False)
                _run_native_compile(cmd, "vqgraphies/" + rel)
                objects.append(obj)
            font_dir = temp_path / "font"
            font_dir.mkdir()
            objects.append(vqg.compile_font(
                zig, arch, NATIVE_TARGETS[arch], vqg_root, font_dir,
                base_flags=["-fPIC", "-ffreestanding", "-fno-stack-protector",
                            "-fno-jump-tables", "-O2", "-std=c11"]))
        if "vqeaf-pixelfx" in libraries:
            # Header-only freestanding C library; ABI headers are also mirrored
            # to framework/application_api so apps can #include them directly.
            pfx = find_pixelfx()
            extra_includes += ["-I", str(pfx / "framework" / "application_api")]
        for source in c_sources:
            obj = temp_path / (source.stem + ".o")
            cmd = native_compile_command(zig, arch, source, obj, project,
                                         includes=extra_includes)
            _run_native_compile(cmd, source.name)
            objects.append(obj)
        if protect:
            module = load_qenseal().seal_objects(
                qen, qenlink, zig, arch, abi_version, objects, temp_path)
        else:
            linked = qenlink.link_objects(objects, arch)
            if not linked["code"]:
                raise ValueError("native module has no code section")
            module = qen.build_module(
                linked["code"], linked["rodata"], linked["data"],
                linked["bss_size"], linked["exports"], arch=arch,
                min_api=abi_version, abi_version=abi_version,
                entry_offset=linked["entry_offset"])
    output = project / entry
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(module)
    return module


def resolve_protect(config, protect=None):
    """Tri-state --protect flag > package.json "protect" > VQEAF_PROTECT env."""
    if protect is None:
        if isinstance(config.get("protect"), bool):
            protect = config["protect"]
        elif os.environ.get("VQEAF_PROTECT", "").strip().lower() in ("1", "true", "yes", "on"):
            protect = True
        else:
            protect = False
    return bool(protect)


def compile_project(project, mode, sdk, target=None, output=None, protect=None):
    if mode not in ("release", "debug"):
        raise ValueError("Build mode must be release or debug")
    output_path = None
    if output is not None:
        output_path = Path(output).expanduser()
        if not output_path.is_absolute():
            output_path = (Path.cwd() / output_path).resolve()
        else:
            output_path = output_path.resolve()
        if output_path.suffix.lower() not in (".vqg", ".qeapp"):
            raise ValueError("--output must end with .vqg (or .qeapp for legacy script projects)")
    project = project.resolve()
    config = json.loads(project_file(project, "packaging/package.json").read_bytes())
    package_name = validate_packaging(config)
    protect = resolve_protect(config, protect)
    manifest_data = project_file(project, "manifest.json").read_bytes()
    manifest = json.loads(manifest_data)
    errors = sdk.validate_manifest(manifest)
    if errors:
        raise ValueError("\n".join(errors))
    project_arch = canonical_arch((manifest.get("architecture") or ["arm64"])[0])
    target_arch = None
    if target:
        target_arch = canonical_arch(target)
        if target_arch not in ("arm64", "x86_64"):
            raise ValueError("unsupported build target: %s" % target)
    entry = manifest["entry"]
    if target_arch:
        desired = entry
        if entry.startswith("native/"):
            parts = entry.split("/")
            if len(parts) >= 3:
                parts[1] = target_arch
                desired = "/".join(parts)
        if manifest.get("architecture") != [target_arch] or desired != entry:
            manifest["architecture"] = [target_arch]
            manifest["entry"] = desired
            entry = desired
            manifest_data = (json.dumps(manifest, indent=2, ensure_ascii=False)
                             + "\n").encode("utf-8")
            errors = sdk.validate_manifest(manifest)
            if errors:
                raise ValueError("\n".join(errors))
    native = manifest.get("runtime") == "native" or str(entry).endswith(".qen")
    if protect and not native:
        raise ValueError("--protect only applies to native format_version 2 .vqg projects")
    if target_arch and not native:
        raise ValueError("--target only applies to native QEAPP projects")
    language = None
    if native:
        if not entry or entry.startswith("/") or ".." in Path(entry).parts:
            raise ValueError("Unsafe native entry path")
        if len(entry.encode("utf-8")) >= 128:
            raise ValueError("Violet runtime entry path must be shorter than 128 bytes")
        sources = []
    else:
        if not entry.startswith("src/"):
            raise ValueError("The project entry must be inside src/")
        if len(entry.encode("utf-8")) >= 128:
            raise ValueError("Violet runtime entry path must be shorter than 128 bytes")
        sources = [entry] + [file.relative_to(project).as_posix()
                             for file in sorted((project / "libs").rglob("*.qe"))]
    compiled = []
    mapping = []
    originals = {}
    print_bytes = 0
    for name in sources:
        text = project_file(project, name).read_text(encoding="utf-8")
        errors = sdk.compile_qe(text)
        if errors:
            raise ValueError("\n".join(f"{name}: {error}" for error in errors))
        originals[name] = text
        for line_number, line in enumerate(text.splitlines(), 1):
            stripped = line.strip()
            if stripped.startswith("print "):
                print_bytes += len(stripped[6:].strip()[1:-1].encode("utf-8")) + 1
                if print_bytes >= 512:
                    raise ValueError(f"{name}: line {line_number}: combined print output exceeds 511 bytes")
            if mode == "release" and (not line.strip() or line.lstrip().startswith("#")):
                continue
            compiled.append(line)
            mapping.append({"compiled_line": len(compiled),
                            "source": name, "line": line_number})

    if native:
        qen = load_qen()
        arch = canonical_arch((manifest.get("architecture") or ["arm64"])[0])
        abi_version = int(manifest.get("abi_version") or 6)
        if abi_version not in qen.SUPPORTED_ABI_VERSIONS or not 2 <= abi_version <= 14:
            raise ValueError("native abi_version must be between 2 and 14 (QEAF OS .qen modules support ABI 2..14), got %s"
                             % abi_version)
        language = config.get("language")
        if language not in (None, "c", "rust"):
            raise ValueError("Packaging language must be c or rust")
        c_sources = []
        rust_sources = []
        if (project / "src").is_dir():
            for pattern, destination in (("*.c", c_sources), ("*.rs", rust_sources)):
                for file in sorted((project / "src").rglob(pattern)):
                    project_file(project, file.relative_to(project).as_posix())
                    destination.append(file)
        if c_sources and rust_sources:
            raise ValueError("Native projects cannot mix C and Rust sources")
        if language == "rust" and not rust_sources:
            raise ValueError("Rust native projects require Rust sources under src/")
        if language == "c" and rust_sources:
            raise ValueError("C native projects cannot contain Rust sources")
        entry_path = project / entry
        native_sources = rust_sources if rust_sources else c_sources
        if rust_sources:
            local_sdk = project / "sdk" / "rust" / "src"
            module = load_qenrust().compile_rust(
                qen, load_qenlink(), sdk, project, arch, entry, abi_version,
                mode, local_sdk if local_sdk.is_dir() else None, protect=protect)
        elif c_sources:
            module = compile_native(qen, project, arch, c_sources, entry,
                                    abi_version,
                                    libraries=config.get("libraries") or (),
                                    protect=protect)
        elif entry_path.is_file():
            if protect:
                # Projects built by an external toolchain (for example the C++
                # Open City game) ship a prebuilt `.qen` and keep their sources
                # outside src/, so there are no objects for qenseal to encrypt.
                # Package the module as-is instead of failing the whole build;
                # the notice names the file so the caller knows it is unsealed.
                print("[protect] %s is a prebuilt module and cannot be sealed "
                      "without C or Rust sources under src/; packaging it as-is"
                      % entry, file=sys.stderr)
            module = project_file(project, entry).read_bytes()
        else:
            # No sources and no prebuilt module. This used to fall through to
            # qen.build_stub(), which emits a valid but EMPTY module -- the build
            # then reported success and shipped a package that does nothing, with
            # no diagnostic. A scaffolded project carries a stub entry from
            # `qeaf create`, so reaching here means the source tree was deleted
            # or the manifest points at the wrong entry. Fail loudly instead of
            # packaging a module that cannot run.
            raise ValueError(
                "no native sources and no module at the entry path; nothing to "
                "package. Expected Rust/C sources under src/ or a prebuilt "
                "module at %s. If this is a freshly scaffolded project, re-run "
                "`qeaf create` to restore the stub entry." % entry)
        module_errors = qen.validate_module(module, arch)
        if module_errors:
            raise ValueError("\n".join("%s: %s" % (entry, e) for e in module_errors))
        sources = [file.relative_to(project).as_posix()
                   for file in native_sources]
        originals = {name: project_file(project, name).read_text(encoding="utf-8")
                     for name in sources}
        entries = {"manifest.json": manifest_data,
                   entry: module}
    else:
        entries = {"manifest.json": manifest_data,
                   entry: ("\n".join(compiled) + "\n").encode("utf-8")}
    for file in sorted((project / "assets").rglob("*")):
        if file.is_file():
            name = file.relative_to(project).as_posix()
            entries[name] = project_file(project, name).read_bytes()
    icon = manifest.get("icon")
    if icon != "assets/icon.rgba" or icon not in entries or len(entries[icon]) != 64 * 64 * 4:
        raise ValueError("Runtime icon must be assets/icon.rgba, 64x64 BGRA (16384 bytes)")

    if mode == "debug" and not protect:
        source_map = {"format": "qe-debug", "format_version": 1,
                      "entry": entry, "lines": mapping}
        entries["debug/source-map.json"] = (
            json.dumps(source_map, indent=2) + "\n").encode("utf-8")
        for name, text in originals.items():
            entries[f"debug/sources/{name}"] = text.encode("utf-8")
    # VQEAF_PUBLISHER_KEY lets a build sign with the developer's own key, so the
    # IDE build path produces a publisher identity instead of only the shared
    # development HMAC. The signature covers the entries above; the HMAC is
    # computed afterwards and therefore covers PUBLISHER.SIG too.
    publisher_key_path = os.environ.get("VQEAF_PUBLISHER_KEY", "").strip()
    if publisher_key_path:
        publisher = sdk.load_publisher()
        key = publisher.read_key(publisher_key_path)
        entries["PUBLISHER.SIG"] = publisher.make_publisher_entry(entries.items(), key)
    entries["SIGNATURE"] = sdk.package_signature(entries.items()).encode("ascii")
    # Development builds are not size-limited: both ceilings default to the
    # 4 GiB zip-bomb guard. Set VQEAF_QEAPP_MAX_* only to check a smaller budget.
    max_entries = _env_ceiling("VQEAF_QEAPP_MAX_ENTRIES", QEAPP_HARD_CEILING)
    if len(entries) > max_entries:
        raise ValueError(
            "package has %d entries; limit is %d (VQEAF_QEAPP_MAX_ENTRIES; unset = unlimited)"
            % (len(entries), max_entries)
        )

    output_dir = project / "build" / ("releases" if mode == "release" else "debug")
    output_dir.mkdir(parents=True, exist_ok=True)
    suffix = "-%s" % target_arch if target_arch and target_arch != project_arch else ""
    # .vqg is the compiled QEAF app package (signed ZIP with manifest.json,
    # native/<arch>/app.qen, assets/icon.rgba, SIGNATURE and optional
    # PUBLISHER.SIG — byte-compatible with .qeapp). QEAF Os installs and runs
    # native format_version 2 .vqg exclusively. Legacy format_version 1 .qe
    # scripts are NOT accepted by nova-package, so they keep the .qeapp name
    # instead of masquerading as an installable .vqg.
    ext = ".vqg" if native else ".qeapp"
    if output_path is not None:
        if native and output_path.suffix.lower() != ".vqg":
            raise ValueError("native format_version 2 projects must output .vqg, got %s" % output_path)
        output = output_path
    else:
        output_dir.mkdir(parents=True, exist_ok=True)
        output = output_dir / f"{package_name}{suffix}{ext}"
    output.parent.mkdir(parents=True, exist_ok=True)
    # Temp dir lives beside the destination so Path.replace is same-volume atomic
    # even when --output points at another Windows drive.
    with tempfile.TemporaryDirectory(prefix="qecompile-", dir=output.parent) as temp:
        package = Path(temp) / output.name
        with zipfile.ZipFile(package, "w", zipfile.ZIP_STORED) as archive:
            for name, data in sorted(entries.items()):
                archive.writestr(zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0)), data)
        max_bytes = _env_ceiling("VQEAF_QEAPP_MAX_BYTES", QEAPP_HARD_CEILING)
        if package.stat().st_size > max_bytes:
            raise ValueError(
                "package is %d bytes; limit is %d (VQEAF_QEAPP_MAX_BYTES; unset = unlimited)"
                % (package.stat().st_size, max_bytes)
            )
        errors = sdk.validate_package(package)
        if errors:
            raise ValueError("\n".join(errors))
        if language == "rust":
            sdk.load_qeapp().preview_package(package)
        package.replace(output)
    print(f"{mode}: compiled {len(sources)} sources, signed and validated {output}")
    if protect:
        print("protect: ChaCha20-encrypted code/rodata/data inside a standard QEN1 .qen"
              " (decrypts in RAM on first lifecycle call; debug source files omitted)")
    if not native:
        print("note: format_version 1 script package uses .qeapp for legacy tooling; "
              "QEAF OS (nova-package) installs native format_version 2 .qen packages (.vqg).")
    return output


def main(argv=None):
    parser = argparse.ArgumentParser(description="Compile QEAPP projects into signed packages (.vqg native, .qeapp legacy script)")
    parser.add_argument("--config", choices=("release", "debug", "all"), default="all")
    parser.add_argument("--target", choices=("arm64", "aarch64", "x86_64"),
                        default=None, help="Override the native architecture")
    parser.add_argument("--project", type=Path, default=Path.cwd())
    parser.add_argument("--output", "-o", type=Path, default=None,
                        help="Write package to this path (requires a single --config, not 'all')")
    parser.add_argument("--protect", dest="protect", action="store_true", default=None,
                        help="Encrypt native .qen code/rodata/data with a fresh ChaCha20 key "
                             "(standard QEN1 header, decrypts in RAM at runtime)")
    parser.add_argument("--no-protect", dest="protect", action="store_false",
                        help="Override packaging/package.json protect=true for this build")
    parser.add_argument("--sdk", type=Path,
                        default=Path(__file__).resolve().parents[1] / "cli" / "qeaf.py")
    args = parser.parse_args(argv)
    if args.output is not None and args.config == "all":
        print("ERROR: --output requires a single --config (release or debug), not 'all'", file=sys.stderr)
        return 1
    try:
        sdk = load_sdk(args.sdk)
        for mode in (("release", "debug") if args.config == "all" else (args.config,)):
            compile_project(args.project, mode, sdk, target=args.target,
                            output=args.output, protect=args.protect)
    except (OSError, ValueError) as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
