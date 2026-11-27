from __future__ import annotations

import os
import re
import shutil
import subprocess
from collections import Counter
from collections.abc import Callable, Sequence
from pathlib import Path

from .config import ensure_config_files, load_config
from .ninja import write_build_file
from .overlay import LEGACY_OVERLAY_DIR, OVERLAY_DIR, prepare_overlays

_ANCHOR = re.compile(r"@anchor\s+(spec_[A-Za-z0-9_]+)")
_GENERATED_HEADERS = (
    ("cpu.generated.h", "getcpufile"),
    ("table-fans.generated.h", "getpwmfiles"),
)


class BuildError(Exception):
    pass


def _run(command: Sequence[str], root: Path) -> None:
    try:
        subprocess.run(tuple(command), cwd=root, check=True)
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


def _prepare(root: Path) -> None:
    ensure_config_files(root)
    _generate_headers(root)
    normal, legacy = prepare_overlays(root)
    write_build_file(load_config(root), normal, legacy)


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


def check(root: Path) -> None:
    _build_targets(root, ("cfan-test",))
    _run((str(root / "cfan-test"),), root)


def check_legacy(root: Path) -> None:
    _build_targets(root, ("cfan-test-legacy-nvml",))
    _run((str(root / "cfan-test-legacy-nvml"),), root)


def _remove_artifacts(root: Path) -> None:
    _run(["ninja", "-f", "build.ninja", "-t", "clean"], root)
    for depfile in root.glob("*.d"):
        depfile.unlink()
    for state in (".ninja_log", ".ninja_deps"):
        path = root / state
        if path.exists():
            path.unlink()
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


def spec_check(root: Path) -> None:
    paths = sorted((*root.glob("*.c"), *root.glob("*.h")))
    paths.extend(sorted((root / "tests").glob("*.c")))
    paths.extend(sorted((root / "tests").glob("*.h")))
    anchors = [
        match.group(1)
        for path in paths
        for match in _ANCHOR.finditer(path.read_text(encoding="utf-8"))
    ]
    duplicates = sorted(name for name, count in Counter(anchors).items() if count > 1)
    if duplicates:
        raise BuildError("duplicate spec anchors: " + ", ".join(duplicates))
    print(f"spec-check: {len(anchors)} unique anchors")


COMMANDS: dict[str, Callable[[Path], None]] = {
    "build": build,
    "all": build_all,
    "debug": debug,
    "test": test,
    "check": check,
    "check-legacy-nvml": check_legacy,
    "clean": clean,
    "distclean": distclean,
    "config": config_command,
    "enable-cuda": enable_cuda,
    "disable-cuda": disable_cuda,
    "install": install,
    "uninstall": uninstall,
    "spec-check": spec_check,
}
