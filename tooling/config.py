from __future__ import annotations

import os
import re
import shlex
import shutil
from dataclasses import dataclass
from pathlib import Path
from typing import cast

_ASSIGNMENT = re.compile(
    r"^(?P<name>[A-Za-z_][A-Za-z0-9_]*)\s*(?P<op>\+=|\?=|=)\s*(?P<value>.*)$"
)
_VARIABLE = re.compile(r"\$\((?P<name>[A-Za-z_][A-Za-z0-9_]*)\)")

BASE_CFLAGS = (
    "-g",
    "-O2",
    "-march=native",
    "-flto",
    "-fanalyzer",
    "-Wno-unknown-warning-option",
    "-Warray-bounds",
    "-Wnull-dereference",
    "-Wformat",
    "-Wunused",
    "-Wwrite-strings",
)
DEV_DROPPED_CFLAGS = frozenset({"-march=native", "-flto", "-fanalyzer"})
DEBUG_CFLAGS = ("-DDEBUG=1", "-DEXIT_SLOW=1", "-g")
BASE_REQUIRED_HEADERS = (
    "config.h",
    "cpu.generated.h",
    "table-fans.generated.h",
    "table-temp.h",
    "path.h",
    "step.h",
    "temp.h",
    "util.h",
)
TEST_SOURCES = (
    "cfan.c",
    "cfan-print.c",
    "curve.c",
    "config.h",
    "macros.h",
    "util.h",
    "step.h",
    "temp.h",
    "path.h",
    "cfan.h",
    "gpu-nvidia.h",
    "table-temp.h",
    "table-temp.def.h",
    "cpu.generated.h",
    "table-fans.generated.h",
    "lib/binaryfs/binaryfs.h",
    "tests/fake_nvml.h",
)
TEST_WRAP_FLAGS = (
    "-Wl,--wrap=access",
    "-Wl,--wrap=glob",
    "-Wl,--wrap=signal",
    "-Wl,--wrap=open",
    "-Wl,--wrap=close",
    "-Wl,--wrap=mkdir",
    "-Wl,--wrap=chmod",
    "-Wl,--wrap=fchmod",
    "-Wl,--wrap=malloc",
    "-Wl,--wrap=regcomp",
    "-Wl,--wrap=read",
    "-Wl,--wrap=pread",
    "-Wl,--wrap=write",
    "-Wl,--wrap=pwrite",
    "-Wl,--wrap=nanosleep",
    "-Wl,--wrap=calloc",
)
@dataclass(frozen=True)
class TestGroup:
    key: str
    path: Path
    sources: tuple[tuple[str, str | None], ...]
    headers: tuple[str, ...] = ()


TEST_GROUPS = (
    TestGroup("unit-util-util", Path("test/unit/util/util"), (), ("util.h",)),
    TestGroup("unit-step-step", Path("test/unit/step/step"), (), ("step.h",)),
    TestGroup("unit-temp-temp", Path("test/unit/temp/temp"), (), ("temp.h",)),
    TestGroup("unit-path-path", Path("test/unit/path/path"), (), ("path.h",)),
    TestGroup("unit-cfan-cfan", Path("test/unit/cfan/cfan"), (("cfan.c", "cfan_main"),)),
    TestGroup(
        "unit-cfan-print-cfan-print",
        Path("test/unit/cfan-print/cfan-print"),
        (("cfan.c", "cfan_main"), ("cfan-print.c", "cfan_print_main")),
    ),
    TestGroup("unit-curve-curve", Path("test/unit/curve/curve"), (("curve.c", None),)),
    TestGroup(
        "unit-gpu-nvidia-gpu-nvidia",
        Path("test/unit/gpu-nvidia/gpu-nvidia"),
        (("cfan.c", "cfan_main"),),
    ),
    TestGroup(
        "integration-cfan-cfan",
        Path("test/integration/cfan/cfan"),
        (("cfan.c", "cfan_main"), ("cfan-print.c", "cfan_print_main")),
    ),
)
HARNESS_HEADERS = ("test/include/harness.h", "test/include/fixture_cfan.h")


@dataclass(frozen=True)
class BuildConfig:
    root: Path
    cc: str
    cflags: tuple[str, ...]
    debugflags: tuple[str, ...]
    cppflags: tuple[str, ...]
    ldflags: tuple[str, ...]
    required_headers: tuple[str, ...]
    test_sources: tuple[str, ...]
    wrap_flags: tuple[str, ...]
    profile: str = "release"
    ccache: str | None = None

    @property
    def build_file(self) -> Path:
        return self.root / "build.ninja"


def _group(match: re.Match[str], group: int | str) -> str:
    return cast(str, match.group(group))


def ensure_config_files(root: Path) -> None:
    pairs = (
        ("config.mk", "config.def.mk"),
        ("config.h", "config.def.h"),
        ("table-temp.h", "table-temp.def.h"),
    )
    for target, default in pairs:
        if not (root / target).exists():
            shutil.copy2(root / default, root / target)


def _parse_assignments(text: str) -> dict[str, str]:
    values: dict[str, str] = {}
    for line in text.splitlines():
        stripped = line.strip()
        if not stripped or stripped.startswith("#"):
            continue
        assignment = stripped.split("#", 1)[0].strip()
        match = _ASSIGNMENT.match(assignment)
        if match is None:
            continue
        name = _group(match, "name")
        operator = _group(match, "op")
        value = _group(match, "value").strip()
        if operator == "+=":
            previous = values.get(name, "")
            values[name] = f"{previous} {value}".strip()
        elif operator == "?=":
            values.setdefault(name, value)
        else:
            values[name] = value
    return values


def _expand(value: str, values: dict[str, str], seen: frozenset[str] = frozenset()) -> str:
    def replace(match: re.Match[str]) -> str:
        name = _group(match, "name")
        if name in seen:
            return _group(match, 0)
        return _expand(values.get(name, ""), values, seen | {name})

    current = value
    for _ in range(16):
        expanded = _VARIABLE.sub(replace, current)
        if expanded == current:
            return expanded.strip()
        current = expanded
    return current.strip()


def _resolve_profile() -> str:
    profile = os.environ.get("CFAN_PROFILE", "release").strip().lower() or "release"
    if profile not in {"release", "dev"}:
        raise ValueError(f"unsupported CFAN_PROFILE={profile!r}; expected dev or release")
    return profile


def load_config(root: Path) -> BuildConfig:
    ensure_config_files(root)
    try:
        profile = _resolve_profile()
    except ValueError as exc:
        from .commands import BuildError

        raise BuildError(str(exc)) from exc
    values = _parse_assignments((root / "config.mk").read_text(encoding="utf-8"))
    ldflags = tuple(shlex.split(_expand(values.get("LDFLAGS_CUDA", ""), values)))
    extra_headers = tuple(_expand(values.get("REQ_CUDA", ""), values).split())
    cppflags = tuple(shlex.split(_expand(values.get("CPPFLAGS", ""), values)))
    cppflags += tuple(shlex.split(os.environ.get("CPPFLAGS", "")))
    env_ldflags = tuple(shlex.split(os.environ.get("LDFLAGS", "")))
    cflags: tuple[str, ...] = BASE_CFLAGS
    if profile == "dev":
        cflags = tuple(flag for flag in BASE_CFLAGS if flag not in DEV_DROPPED_CFLAGS)
    ccache = shutil.which("ccache")
    return BuildConfig(
        root=root,
        cc=os.environ.get("CC", "cc"),
        cflags=cflags,
        debugflags=DEBUG_CFLAGS,
        cppflags=cppflags,
        ldflags=ldflags + env_ldflags,
        required_headers=BASE_REQUIRED_HEADERS + extra_headers,
        test_sources=TEST_SOURCES,
        wrap_flags=TEST_WRAP_FLAGS,
        profile=profile,
        ccache=ccache,
    )
