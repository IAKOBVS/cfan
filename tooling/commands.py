from __future__ import annotations

import json
import os
import re
import shlex
import shutil
import subprocess
import tempfile
from collections import Counter
from collections.abc import Callable, Sequence
from dataclasses import replace
from pathlib import Path

from .config import TEST_GROUPS, BuildConfig, ensure_config_files, load_config
from .ninja import write_build_file
from .overlay import LEGACY_OVERLAY_DIR, OVERLAY_DIR, prepare_overlays

_ANCHOR = re.compile(r"@anchor\s+(spec_[A-Za-z0-9_]+)")
_CONTRACT = re.compile(r"\b(contract_[A-Za-z0-9_]+)\(void\)")
_SPEC_TOKEN = re.compile(r"\bspec_[A-Za-z0-9_]+\b")
# Non-function/spec-only anchors that do not require a registered TEST case.
# These are string globals, macros, typedefs, enums, globals, and config tables.
_SPEC_CHECK_EXEMPT = frozenset({
    "spec_ASSERT_FUNC",
    "spec_ATTR_INLINE",
    "spec_CFAN_ASSERT",
    "spec_ATTR_INLINE_",
    "spec_DBG",
    "spec_DIE",
    "spec_DIE_GRACEFUL",
    "spec_HAS_ATTRIBUTE",
    "spec_HAS_BUILTIN",
    "spec_HAVE_NANOSLEEP",
    "spec_LEN",
    "spec_MAX",
    "spec_MIN",
    "spec_NVML_HEADER",
    "spec_NV_DIE_GRACEFUL",
    "spec_PWM_ENABLE",
    "spec_STEPUP_SPIKE",
    "spec_S_LEN",
    "spec_S_LITERAL",
    "spec_TO_PWM",
    "spec_USE_NVML_DEVICEGETTEMPERATUREV",
    "spec_c_table_temptospeed_high",
    "spec_c_table_temptospeed_med",
    "spec_cfan_globals",
    "spec_cfan_print_macros",
    "spec_cfan_temp_cpu_globals",
    "spec_config_controls",
    "spec_config_gpu_temp",
    "spec_config_gpu_temp_stale",
    "spec_config_paths",
    "spec_fn_temp",
    "spec_fn_temp_init",
    "spec_likely_unlikely",
    "spec_nv_device",
    "spec_nv_device_count",
    "spec_nv_inited",
    "spec_nv_ret",
    "spec_points_med",
    "spec_usage",
})
_GENERATED_HEADERS = (
    ("cpu.generated.h", "getcpufile"),
    ("table-fans.generated.h", "getpwmfiles"),
)
# Production-only sources reported by `coverage` (headers are header-only code).
_COVERAGE_FILTERS = (
    r".*/cfan\.c$",
    r".*/cfan-print\.c$",
    r".*/curve\.c$",
    r".*/gpu-nvidia\.h$",
    r".*/path\.h$",
    r".*/step\.h$",
    r".*/temp\.h$",
    r".*/util\.h$",
)
# Flags that are incompatible with accurate gcov line/branch mapping.
_COVERAGE_DROPPED_CFLAGS = frozenset({"-O2", "-march=native", "-flto", "-fanalyzer"})
# Production sources bounded for static analysis.
_SAFETY_SOURCES = ("cfan.c", "cfan-print.c", "curve.c")
# GCC-only flags the clang frontend behind clang-tidy rejects outright.
_CLANG_TIDY_DROPPED_ARGS = frozenset({"-fanalyzer"})
# Flags that are incompatible with ASan/UBSan instrumentation.
_SANITIZER_DROPPED_CFLAGS = frozenset({"-O2", "-march=native", "-flto", "-fanalyzer"})
_SANITIZER_CFLAGS = ("-O1", "-g", "-fno-omit-frame-pointer", "-fsanitize=address,undefined")
# Hidden directory holding every gcov artifact (*.gcno, *.gcda, objects, binaries).
COVERAGE_DIR = Path(".coverage")


class BuildError(Exception):
    pass


def _run(
    command: Sequence[str],
    root: Path,
    env: dict[str, str] | None = None,
) -> None:
    try:
        subprocess.run(tuple(command), cwd=root, check=True, env=env)
    except FileNotFoundError as exc:
        raise BuildError(f"missing executable: {command[0]}") from exc
    except subprocess.CalledProcessError as exc:
        raise BuildError(f"command failed ({exc.returncode}): {' '.join(command)}") from exc


def _generate_headers(root: Path) -> None:
    for target, script in _GENERATED_HEADERS:
        output = root / target
        if output.exists():
            continue
        with output.open("w", encoding="utf-8") as stream:
            try:
                subprocess.run([str(root / script)], cwd=root, stdout=stream, check=True)
            except FileNotFoundError as exc:
                output.unlink(missing_ok=True)
                raise BuildError(f"missing executable: {script}") from exc
            except subprocess.CalledProcessError as exc:
                output.unlink(missing_ok=True)
                raise BuildError(f"command failed ({exc.returncode}): {script}") from exc


def _write_compdb(root: Path) -> None:
    """Export ninja's compile database for clangd/LSP."""
    try:
        result = subprocess.run(
            ("ninja", "-f", "build.ninja", "-t", "compdb", "cc", "ccdebug", "cctest"),
            cwd=root,
            check=True,
            capture_output=True,
            text=True,
        )
    except FileNotFoundError as exc:
        raise BuildError("missing executable: ninja") from exc
    except subprocess.CalledProcessError as exc:
        raise BuildError(f"command failed ({exc.returncode}): ninja -t compdb") from exc
    path = root / "compile_commands.json"
    if not path.exists() or path.read_text(encoding="utf-8") != result.stdout:
        path.write_text(result.stdout, encoding="utf-8")


def _prepare(root: Path) -> None:
    ensure_config_files(root)
    _generate_headers(root)
    normal, legacy = prepare_overlays(root)
    write_build_file(load_config(root), normal, legacy)
    _write_compdb(root)


def _run_ninja(root: Path, targets: Sequence[str]) -> None:
    _run(["ninja", "-f", "build.ninja", *targets], root)


def _build_targets(root: Path, targets: Sequence[str]) -> None:
    _prepare(root)
    _run_ninja(root, targets)


def build(root: Path) -> None:
    _build_targets(root, ("cfan", "cfan-print"))


def build_all(root: Path) -> None:
    _build_targets(root, ("cfan", "cfan-print", "cfan-test", "cfan-test-legacy-nvml"))


def debug(root: Path) -> None:
    _build_targets(root, ("cfan-debug",))


def test(root: Path) -> None:
    _build_targets(root, ("cfan-test",))


def _test_binaries(root: Path, prefix: str) -> tuple[Path, ...]:
    return tuple(root / ".test" / f"{prefix}-{group.key}" for group in TEST_GROUPS)


def check(root: Path) -> None:
    _build_targets(root, ("cfan-test",))
    for binary in _test_binaries(root, "cfan-test"):
        _run((str(binary),), root)


def check_legacy(root: Path) -> None:
    _build_targets(root, ("cfan-test-legacy-nvml",))
    for binary in _test_binaries(root, "cfan-test-legacy-nvml"):
        _run((str(binary),), root)


def _clang_tidy_database(root: Path, destination: Path) -> None:
    """Copy compile_commands.json, dropping flags clang-tidy's clang rejects."""
    entries = json.loads((root / "compile_commands.json").read_text(encoding="utf-8"))
    filtered = []
    for entry in entries:
        entry = dict(entry)
        if "arguments" in entry:
            entry["arguments"] = [
                arg for arg in entry["arguments"] if arg not in _CLANG_TIDY_DROPPED_ARGS
            ]
        if "command" in entry:
            entry["command"] = " ".join(
                arg
                for arg in shlex.split(entry["command"])
                if arg not in _CLANG_TIDY_DROPPED_ARGS
            )
        filtered.append(entry)
    (destination / "compile_commands.json").write_text(
        json.dumps(filtered), encoding="utf-8"
    )


def safety(root: Path) -> None:
    _prepare(root)
    with tempfile.TemporaryDirectory(prefix="cfan-safety-") as tmp:
        database = Path(tmp)
        _clang_tidy_database(root, database)
        _run(
            [
                "clang-tidy",
                "-p",
                str(database),
                "--checks=-*,clang-analyzer-*",
                *_SAFETY_SOURCES,
            ],
            root,
        )


def _coverage_config(root: Path) -> BuildConfig:
    config = load_config(root)
    # -fno-inline (plus the macros.h overlay rewrite) keeps each helper as one
    # function per translation unit; otherwise every call site gets its own
    # gcov branch set and branch coverage becomes meaningless.
    cflags = tuple(
        flag for flag in config.cflags if flag not in _COVERAGE_DROPPED_CFLAGS
    ) + ("-O0", "-fno-inline", "-DCFAN_COVERAGE=1", "--coverage")
    return replace(config, cflags=cflags, ldflags=config.ldflags + ("--coverage",))


def _unit_binaries() -> tuple[str, ...]:
    return tuple(
        f"cfan-test-{group.key}"
        for group in TEST_GROUPS
        if group.path.parts[:2] == ("test", "unit")
    )


def _integration_binaries() -> tuple[str, ...]:
    return tuple(
        f"cfan-test-{group.key}"
        for group in TEST_GROUPS
        if group.path.parts[:2] == ("test", "integration")
    )


def _coverage_binaries() -> tuple[str, ...]:
    # CFAN_COVERAGE_SCOPE allows measuring unit and integration separately;
    # the default covers both suites.
    scope = os.environ.get("CFAN_COVERAGE_SCOPE", "all").strip().lower() or "all"
    if scope == "unit":
        return _unit_binaries()
    if scope == "integration":
        return _integration_binaries()
    return _unit_binaries() + _integration_binaries()


def _run_gcovr(root: Path) -> None:
    command = ["gcovr", "--branch", "--print-summary"]
    for pattern in _COVERAGE_FILTERS:
        command.extend(("--filter", pattern))
    _run(command, root)


def _coverage_env(root: Path) -> dict[str, str]:
    # Compiled objects live under .coverage, so gcov embeds an absolute
    # .../.coverage/<name>.gcda path. Strip it and re-prefix so the data files
    # stay in .coverage no matter where the tree is checked out.
    prefix = (root / COVERAGE_DIR).resolve()
    env = dict(os.environ)
    env["GCOV_PREFIX"] = str(prefix)
    env["GCOV_PREFIX_STRIP"] = str(max(len(prefix.parts) - 1, 0))
    return env


def _remove_gcov_files(directory: Path, *patterns: str, recursive: bool = True) -> None:
    finder = directory.rglob if recursive else directory.glob
    for pattern in patterns:
        for path in finder(pattern):
            path.unlink()


def coverage(root: Path) -> None:
    ensure_config_files(root)
    _generate_headers(root)
    coverage_dir = root / COVERAGE_DIR
    coverage_dir.mkdir(exist_ok=True)
    normal, legacy = prepare_overlays(root, coverage=True)
    write_build_file(_coverage_config(root), normal, legacy, outdir=COVERAGE_DIR)
    targets = tuple(f"{COVERAGE_DIR}/{target}" for target in _coverage_binaries())
    try:
        _run_ninja(root, targets)
        # Reset counters and sweep leftovers from older in-tree coverage runs.
        _remove_gcov_files(coverage_dir, "*.gcda")
        _remove_gcov_files(root, "*.gcda", "*.gcno", "*.gcov", recursive=False)
        env = _coverage_env(root)
        for target in targets:
            _run((str(root / target),), root, env=env)
        _run_gcovr(root)
    finally:
        # Leave the tree configured for normal builds again.
        _prepare(root)


def _sanitizer_config(root: Path) -> BuildConfig:
    config = load_config(root)
    cflags = tuple(
        flag for flag in config.cflags if flag not in _SANITIZER_DROPPED_CFLAGS
    ) + _SANITIZER_CFLAGS
    return replace(config, cflags=cflags)


def asan_ubsan(root: Path) -> None:
    ensure_config_files(root)
    _generate_headers(root)
    normal, legacy = prepare_overlays(root)
    write_build_file(_sanitizer_config(root), normal, legacy)
    targets = tuple(f".test/{name}" for name in _unit_binaries())
    try:
        _run_ninja(root, targets)
        env = dict(os.environ)
        env.setdefault("ASAN_OPTIONS", "detect_leaks=1")
        env.setdefault("UBSAN_OPTIONS", "print_stacktrace=1:halt_on_error=1")
        failures: list[str] = []
        for target in targets:
            try:
                _run((str(root / target),), root, env=env)
            except BuildError:
                failures.append(target)
        if failures:
            raise BuildError("sanitizer failures: " + ", ".join(failures))
    finally:
        # Leave the tree configured for normal builds again.
        _prepare(root)


def _remove_artifacts(root: Path) -> None:
    _run(["ninja", "-f", "build.ninja", "-t", "clean"], root)
    for depfile in root.glob("*.d"):
        depfile.unlink()
    for state in (".ninja_log", ".ninja_deps"):
        path = root / state
        if path.exists():
            path.unlink()
    _remove_gcov_files(root, "*.gcda", "*.gcno", "*.gcov", recursive=False)
    for hidden_dir in (COVERAGE_DIR, Path(".test")):
        path = root / hidden_dir
        if path.exists():
            shutil.rmtree(path)
    for overlay in (OVERLAY_DIR, LEGACY_OVERLAY_DIR):
        if overlay.exists():
            shutil.rmtree(overlay)


def clean(root: Path) -> None:
    _prepare(root)
    _remove_artifacts(root)


def distclean(root: Path) -> None:
    _prepare(root)
    _remove_artifacts(root)
    for name in ("cpu.generated.h", "table-fans.generated.h", "build.ninja"):
        (root / name).unlink(missing_ok=True)


def config_command(root: Path) -> None:
    del root
    print("Automated configuration:")
    print("Usage: python3 build.py [OPTION]...")
    print()
    print("enable-cuda")
    print()
    print("For example, to enable CUDA, run:")
    print("python3 build.py enable-cuda")


def _toggle_cuda(root: Path, enable: bool) -> None:
    ensure_config_files(root)
    config_h = root / "config.h"
    config_mk = root / "config.mk"
    header = config_h.read_text(encoding="utf-8")
    makefile = config_mk.read_text(encoding="utf-8")
    if enable:
        header = re.sub(r"^.*(#.*define USE_CUDA 1).*$", r"\1", header, flags=re.MULTILINE)
        makefile = re.sub(r"^#.*(LDFLAGS_CUDA.*)$", r"\1", makefile, flags=re.MULTILINE)
        makefile = re.sub(r"^#.*(REQ_CUDA.*)$", r"\1", makefile, flags=re.MULTILINE)
    else:
        header = re.sub(r"^(#.*define.*USE_CUDA.*1).*$", r"/* \1 */", header, flags=re.MULTILINE)
        makefile = re.sub(r"^(LDFLAGS_CUDA.*)$", r"# \1", makefile, flags=re.MULTILINE)
        makefile = re.sub(r"^(REQ_CUDA.*)$", r"# \1", makefile, flags=re.MULTILINE)
    if header != config_h.read_text(encoding="utf-8"):
        config_h.write_text(header, encoding="utf-8")
    if makefile != config_mk.read_text(encoding="utf-8"):
        config_mk.write_text(makefile, encoding="utf-8")


def enable_cuda(root: Path) -> None:
    _toggle_cuda(root, True)


def disable_cuda(root: Path) -> None:
    _toggle_cuda(root, False)


def _install_dir() -> Path:
    prefix = Path(os.environ.get("PREFIX", "/usr/local"))
    destdir = os.environ.get("DESTDIR", "")
    if destdir and prefix.is_absolute():
        return Path(destdir) / prefix.relative_to("/") / "bin"
    return Path(destdir) / prefix / "bin"


def install(root: Path) -> None:
    _build_targets(root, ("cfan", "cfan-print"))
    destination = _install_dir()
    destination.mkdir(parents=True, exist_ok=True)
    for name in ("cfan", "cfan-print", "cfan-set-pwm"):
        source = root / name
        try:
            os.chmod(source, 0o755)
            shutil.copy2(source, destination / name)
        except OSError as exc:
            raise BuildError(f"install failed for {name}: {exc}") from exc


def uninstall(root: Path) -> None:
    del root
    target = _install_dir() / "cfan"
    try:
        target.unlink(missing_ok=True)
    except OSError as exc:
        raise BuildError(f"uninstall failed for {target}: {exc}") from exc


def _spec_anchor_base(anchor: str) -> str:
    for prefix in ("spec_c_", "spec_"):
        if anchor.startswith(prefix):
            return anchor[len(prefix):]
    return anchor


def _normalize_spec_name(name: str) -> str:
    return re.sub(r"[^a-z0-9]", "", name.lower())


def _contract_files(root: Path) -> tuple[Path, ...]:
    test_root = root / "test"
    paths = sorted(test_root.rglob("*.c"))
    if not paths:
        raise BuildError("no contract files found under test/")
    group_roots = {root / group.path for group in TEST_GROUPS}
    for path in paths:
        parts = path.relative_to(test_root).parts
        if len(parts) < 4 or parts[0] not in {"unit", "integration"}:
            raise BuildError(f"invalid contract path: {path.relative_to(root)}")
        if "." in parts[-2] or parts[-1] != f"{path.stem}.c" or parts[-2] != path.stem:
            raise BuildError(f"invalid contract path shape: {path.relative_to(root)}")
        if path.parent.parent not in group_roots:
            raise BuildError(f"contract outside configured groups: {path.relative_to(root)}")
    return tuple(paths)


def spec_check(root: Path) -> None:
    paths = sorted((*root.glob("*.c"), *root.glob("*.h")))
    paths.extend(sorted((root / "tests").glob("*.h")))
    paths.extend(sorted((root / "test").rglob("*.h")))
    anchors = [
        match.group(1)
        for path in paths
        for match in _ANCHOR.finditer(path.read_text(encoding="utf-8"))
    ]
    duplicates = sorted(name for name, count in Counter(anchors).items() if count > 1)
    if duplicates:
        raise BuildError("duplicate spec anchors: " + ", ".join(duplicates))

    contracts = _contract_files(root)
    registered: list[str] = []
    markers: dict[str, Path] = {}
    for path in contracts:
        text = path.read_text(encoding="utf-8")
        names = [match.group(1) for match in _CONTRACT.finditer(text)]
        expected = f"contract_{path.stem}"
        if names != [expected]:
            raise BuildError(
                f"expected exactly one {expected} in {path.relative_to(root)}, got {names}"
            )
        registered.extend(names)
        for token in (match.group(0) for match in _SPEC_TOKEN.finditer(text)):
            if token.startswith("spec_") and token not in markers:
                markers[token] = path

    missing: list[str] = []
    for anchor in sorted(set(anchors)):
        if anchor in _SPEC_CHECK_EXEMPT:
            continue
        if anchor in markers:
            continue
        base = _spec_anchor_base(anchor)
        for suffix in ("_cfan_print", "_cfan"):
            if base.endswith(suffix):
                base = base[: -len(suffix)]
                break
        needle = _normalize_spec_name(base)
        fallback = f"contract_{needle}"
        if any(name == fallback or needle in _normalize_spec_name(name) for name in registered):
            continue
        missing.append(anchor)
    if missing:
        raise BuildError(
            "unmapped spec anchors (add contract coverage or explicit exemption): "
            + ", ".join(missing)
        )
    unresolved = sorted(
        token for token in markers if token not in set(anchors) and token not in _SPEC_CHECK_EXEMPT
    )
    if unresolved:
        raise BuildError("contract markers without spec anchors: " + ", ".join(unresolved))
    print(
        f"spec-check: {len(set(anchors))} unique anchors, "
        f"{len(registered)} registered contracts, "
        f"{len(TEST_GROUPS)} groups, "
        f"{len(_SPEC_CHECK_EXEMPT)} exemptions"
    )


COMMANDS: dict[str, Callable[[Path], None]] = {
    "build": build,
    "all": build_all,
    "debug": debug,
    "test": test,
    "check": check,
    "check-legacy-nvml": check_legacy,
    "safety": safety,
    "asan-ubsan": asan_ubsan,
    "coverage": coverage,
    "clean": clean,
    "distclean": distclean,
    "config": config_command,
    "enable-cuda": enable_cuda,
    "disable-cuda": disable_cuda,
    "install": install,
    "uninstall": uninstall,
    "spec-check": spec_check,
}
