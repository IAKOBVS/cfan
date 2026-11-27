from __future__ import annotations

import re
from pathlib import Path

from .config import TEST_SOURCES

OVERLAY_DIR = Path("/tmp/opencode/cfan-test-overlay")
LEGACY_OVERLAY_DIR = Path("/tmp/opencode/cfan-test-overlay-legacy")


def _rewrite(name: str, text: str, legacy: bool) -> str:
    lines = text.splitlines(keepends=True)
    rewritten: list[str] = []
    for line in lines:
        if name == "gpu-nvidia.h":
            line = re.sub(r'define NVML_HEADER .*', 'define NVML_HEADER "fake_nvml.h"', line)
            if legacy:
                line = re.sub(
                    r"define USE_NVML_DEVICEGETTEMPERATUREV 1",
                    "define USE_NVML_DEVICEGETTEMPERATUREV 0",
                    line,
                )
        elif name == "config.h":
            line = re.sub(r'define CFAN_PATH .*', 'define CFAN_PATH "/tmp/opencode/cfan-test-runtime"', line)
            line = re.sub(r"define CFAN_PRINT_TEMP_CPU .*", "define CFAN_PRINT_TEMP_CPU 1", line)
        elif name == "table-temp.h":
            line = line.replace("/* nv_temp_gpu_get_max, */", "nv_temp_gpu_get_max,")
            line = line.replace("/* nv_init, */", "nv_init,")
            line = line.replace(
                "static const fn_temp c_table_fn_temps[]",
                "static fn_temp c_table_fn_temps[]",
            )
        rewritten.append(line)
    return "".join(rewritten)


def _write_if_changed(path: Path, data: bytes) -> None:
    if path.exists() and path.read_bytes() == data:
        return
    path.write_bytes(data)


def _prepare(root: Path, destination: Path, legacy: bool) -> Path:
    destination.mkdir(parents=True, exist_ok=True)
    for source in TEST_SOURCES:
        data = (root / source).read_bytes()
        name = Path(source).name
        if name in {"gpu-nvidia.h", "config.h", "table-temp.h"}:
            text = data.decode("utf-8")
            data = _rewrite(name, text, legacy).encode("utf-8")
        _write_if_changed(destination / name, data)
    return destination


def prepare_overlays(root: Path) -> tuple[Path, Path]:
    normal = _prepare(root, OVERLAY_DIR, False)
    legacy = _prepare(root, LEGACY_OVERLAY_DIR, True)
    return normal, legacy
