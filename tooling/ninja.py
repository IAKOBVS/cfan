from __future__ import annotations

from collections.abc import Iterable
from pathlib import Path

from .config import HARNESS_HEADERS, TEST_GROUPS, BuildConfig
from .overlay import write_runners


def _flags(values: tuple[str, ...]) -> str:
    return " ".join(values)


def _paths(values: Iterable[str | Path]) -> str:
    return " ".join(str(value) for value in values)


def write_build_file(
    config: BuildConfig,
    normal_overlay: Path,
    legacy_overlay: Path,
    outdir: Path | None = None,
) -> Path:
    def _output(name: str) -> str:
        return f"{outdir}/{name}" if outdir is not None else name

    # Test executables and their objects never sit in the repo root.
    test_root = Path(".test") if outdir is None else Path(outdir)

    def _test_output(name: str) -> str:
        return f"{test_root}/{name}"

    required = _flags(config.required_headers)
    launcher = f"{config.ccache} " if config.ccache else ""
    # Asserts are opt-in: only debug/test builds define ENABLE_ASSERTS.
    assert_cflags = _flags(config.cflags + ("-DENABLE_ASSERTS",))
    compile_cmd = f"{launcher}$cc $cflags $cppflags -MMD -MF $out.d -c $in -o $out"
    compile_debug_cmd = (
        f"{launcher}$cc $debugflags $assertcflags $cppflags -MMD -MF $out.d -c $in -o $out"
    )
    compile_test_cmd = f"{launcher}$cc $assertcflags $testcppflags -MMD -MF $out.d -c $in -o $out"
    link_cmd = "$cc -o $out $in $cflags $ldflags"
    test_ldflags = f"{_flags(config.ldflags)} {_flags(config.wrap_flags)}".strip()
    include_dir = config.root / "test/include"
    normal_entries = write_runners(config.root, normal_overlay)
    legacy_entries = write_runners(config.root, legacy_overlay)
    lines = [
        "ninja_required_version = 1.11",
        f"cc = {config.cc}",
        f"ccache = {config.ccache or ''}",
        f"profile = {config.profile}",
        f"cflags = {_flags(config.cflags)}",
        f"assertcflags = {assert_cflags}",
        f"debugflags = {_flags(config.debugflags)}",
        f"cppflags = {_flags(config.cppflags)}",
        f"ldflags = {_flags(config.ldflags)}",
        f"testldflags = {test_ldflags}",
        "",
        "rule cc",
        f"  command = {compile_cmd}",
        "  depfile = $out.d",
        "  deps = gcc",
        "  description = CC $out",
        "",
        "rule ccdebug",
        f"  command = {compile_debug_cmd}",
        "  depfile = $out.d",
        "  deps = gcc",
        "  description = CC $out",
        "",
        "rule cctest",
        f"  command = {compile_test_cmd}",
        "  depfile = $out.d",
        "  deps = gcc",
        "  description = CC $out",
        "",
        "rule link",
        f"  command = {link_cmd}",
        "  description = LINK $out",
        "",
        f"build {_output('cfan.o')}: cc cfan.c | {required}",
        f"build {_output('cfan-print.o')}: cc cfan-print.c | {required}",
        f"build {_output('cfan-debug.o')}: ccdebug cfan.c | {required}",
    ]

    normal_binaries: list[str] = []
    legacy_binaries: list[str] = []
    for prefix, entries, overlay, binaries in (
        ("cfan-test", normal_entries, normal_overlay, normal_binaries),
        ("cfan-test-legacy-nvml", legacy_entries, legacy_overlay, legacy_binaries),
    ):
        overlay_inputs = tuple(
            overlay / Path(source).name for source in config.test_sources
        )
        for group, runner, contracts in entries:
            object_name = _test_output(f"{prefix}-{group.key}.o")
            binary_name = _test_output(f"{prefix}-{group.key}")
            dependencies = overlay_inputs + tuple(config.root / header for header in HARNESS_HEADERS) + contracts
            test_cppflags = f"-I {overlay} -I {include_dir}"
            lines.extend(
                [
                    f"build {object_name}: cctest {runner} | {_paths(dependencies)}",
                    f"  testcppflags = {test_cppflags}",
                    f"build {binary_name}: link {object_name}",
                    "  ldflags = $testldflags",
                ]
            )
            binaries.append(binary_name)
        lines.append("")

    lines.extend(
        [
            f"build {_output('cfan')}: link {_output('cfan.o')}",
            f"build {_output('cfan-print')}: link {_output('cfan-print.o')}",
            f"build {_output('cfan-debug')}: link {_output('cfan-debug.o')}",
            f"build cfan-test: phony {_paths(tuple(normal_binaries))}",
            f"build cfan-test-legacy-nvml: phony {_paths(tuple(legacy_binaries))}",
            "",
            f"default {_output('cfan')} {_output('cfan-print')}",
            "",
        ]
    )
    config.build_file.write_text("\n".join(lines), encoding="utf-8")
    return config.build_file
