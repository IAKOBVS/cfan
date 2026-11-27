from __future__ import annotations

import sys
from collections.abc import Sequence
from dataclasses import dataclass
from pathlib import Path

from tooling.commands import COMMANDS, BuildError

ROOT = Path(__file__).resolve().parent


@dataclass(frozen=True)
class CliArgs:
    command: str


def _usage() -> str:
    return f"usage: build.py <{','.join(sorted(COMMANDS))}>"


def parse_args(argv: Sequence[str]) -> CliArgs:
    if len(argv) == 1 and argv[0] in {"-h", "--help"}:
        print(_usage())
        print()
        print("commands:")
        for command in sorted(COMMANDS):
            print(f"  {command}")
        raise SystemExit(0)
    if len(argv) != 1:
        print(_usage(), file=sys.stderr)
        raise SystemExit(2)
    command = argv[0]
    if command not in COMMANDS:
        print(f"error: unknown command: {command}", file=sys.stderr)
        print(_usage(), file=sys.stderr)
        raise SystemExit(2)
    return CliArgs(command=command)


def main(argv: Sequence[str] | None = None) -> int:
    args = parse_args(sys.argv[1:] if argv is None else tuple(argv))
    try:
        COMMANDS[args.command](ROOT)
    except BuildError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
