from __future__ import annotations

from pathlib import Path

from .config import BuildConfig


def _flags(values: tuple[str, ...]) -> str:
    return " ".join(values)


def _paths(values: tuple[Path, ...]) -> str:
    return " ".join(str(value) for value in values)


def write_build_file(
    config: BuildConfig,
    normal_overlay: Path,
    legacy_overlay: Path,
) -> Path:
    required = _flags(config.required_headers)
    normal_source = normal_overlay / "test.c"
    legacy_source = legacy_overlay / "test.c"
    normal_headers = tuple(
        normal_overlay / Path(source).name
        for source in config.test_sources
        if Path(source).name != "test.c"
    )
    legacy_headers = tuple(
        legacy_overlay / Path(source).name
        for source in config.test_sources
        if Path(source).name != "test.c"
    )
    test_ldflags = f"{_flags(config.ldflags)} {_flags(config.wrap_flags)}".strip()
    lines = [
        "ninja_required_version = 1.11",
        f"cc = {config.cc}",
        f"cflags = {_flags(config.cflags)}",
        f"debugflags = {_flags(config.debugflags)}",
        f"cppflags = {_flags(config.cppflags)}",
        f"ldflags = {_flags(config.ldflags)}",
        f"testldflags = {test_ldflags}",
        "",
        "rule cc",
        "  command = $cc -o $out $in $cflags $cppflags $ldflags -MMD -MF $out.d",
        "  depfile = $out.d",
        "  deps = gcc",
        "  description = CC $out",
        "",
        "rule ccdebug",
        "  command = $cc -o $out $in $debugflags $cflags $cppflags $ldflags -MMD -MF $out.d",
        "  depfile = $out.d",
        "  deps = gcc",
        "  description = CC $out",
        "",
        f"build cfan: cc cfan.c | {required}",
        f"build cfan-print: cc cfan-print.c | {required}",
        f"build cfan-debug: ccdebug cfan.c | {required}",
        f"build cfan-test: cc {normal_source} | {_paths(normal_headers)}",
        "  ldflags = $testldflags",
        f"build cfan-test-legacy-nvml: cc {legacy_source} | {_paths(legacy_headers)}",
        "  ldflags = $testldflags",
        "",
        "default cfan cfan-print",
        "",
    ]
    config.build_file.write_text("\n".join(lines), encoding="utf-8")
    return config.build_file
