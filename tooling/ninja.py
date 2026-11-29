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
    launcher = f"{config.ccache} " if config.ccache else ""
    compile_cmd = f"{launcher}$cc $cflags $cppflags -MMD -MF $out.d -c $in -o $out"
    compile_debug_cmd = (
        f"{launcher}$cc $debugflags $cflags $cppflags -MMD -MF $out.d -c $in -o $out"
    )
    link_cmd = "$cc -o $out $in $cflags $ldflags"
    lines = [
        "ninja_required_version = 1.11",
        f"cc = {config.cc}",
        f"ccache = {config.ccache or ''}",
        f"profile = {config.profile}",
        f"cflags = {_flags(config.cflags)}",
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
        "rule link",
        f"  command = {link_cmd}",
        "  description = LINK $out",
        "",
        f"build cfan.o: cc cfan.c | {required}",
        f"build cfan-print.o: cc cfan-print.c | {required}",
        f"build cfan-debug.o: ccdebug cfan.c | {required}",
        f"build cfan-test.o: cc {normal_source} | {_paths(normal_headers)}",
        f"build cfan-test-legacy-nvml.o: cc {legacy_source} | {_paths(legacy_headers)}",
        "",
        "build cfan: link cfan.o",
        "build cfan-print: link cfan-print.o",
        "build cfan-debug: link cfan-debug.o",
        "build cfan-test: link cfan-test.o",
        "  ldflags = $testldflags",
        "build cfan-test-legacy-nvml: link cfan-test-legacy-nvml.o",
        "  ldflags = $testldflags",
        "",
        "default cfan cfan-print",
        "",
    ]
    config.build_file.write_text("\n".join(lines), encoding="utf-8")
    return config.build_file
