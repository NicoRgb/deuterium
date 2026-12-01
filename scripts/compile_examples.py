#!/usr/bin/env python3
"""Compile one example with the compiler's debug output enabled."""

from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
EXAMPLES_DIR = ROOT / "examples"
DEFAULT_COMPILER = ROOT / "build" / "debug" / "deuterium"


def example_files() -> list[Path]:
    return sorted(path for path in EXAMPLES_DIR.glob("*.c") if path.is_file())


def print_examples(files: list[Path]) -> None:
    for index, path in enumerate(files, start=1):
        print(f"{index}. {path.stem}")


def choose_example(files: list[Path], selected: str | None) -> Path | None:
    if selected:
        name = Path(selected).stem
        for path in files:
            if path.stem == name:
                return path
        print(f"Unknown example '{selected}'. Available examples:", file=sys.stderr)
        print_examples(files)
        return None

    if not sys.stdin.isatty():
        print("Choose an example with --example NAME (or use --list).", file=sys.stderr)
        return None

    print("Choose an example to compile (q to quit):")
    print_examples(files)
    while True:
        answer = input("> ").strip()
        if answer.lower() in {"q", "quit", "exit"}:
            return None
        if answer.isdigit() and 1 <= int(answer) <= len(files):
            return files[int(answer) - 1]
        print(f"Enter a number from 1 to {len(files)}, or q to quit.")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--example",
        help="example filename or stem; without this option, show a numbered menu",
    )
    parser.add_argument(
        "--compiler",
        type=Path,
        default=DEFAULT_COMPILER,
        help=f"compiler executable (default: {DEFAULT_COMPILER.relative_to(ROOT)})",
    )
    parser.add_argument(
        "--output",
        type=Path,
        help="assembly output path (default: build/examples/<example>.s)",
    )
    parser.add_argument("--list", action="store_true", help="list available examples and exit")
    args = parser.parse_args()

    files = example_files()
    if not files:
        print(f"No C examples found in {EXAMPLES_DIR}", file=sys.stderr)
        return 1

    if args.list:
        print_examples(files)
        return 0

    source = choose_example(files, args.example)
    if source is None:
        return 0 if args.example is None and sys.stdin.isatty() else 1

    compiler = args.compiler.expanduser()
    if not compiler.is_absolute():
        compiler = (Path.cwd() / compiler).resolve()
    if not compiler.is_file():
        print(f"Compiler not found: {compiler}", file=sys.stderr)
        print("Build it with: cmake --preset debug && cmake --build --preset debug", file=sys.stderr)
        return 1

    output = args.output
    if output is None:
        output = ROOT / "build" / "examples" / f"{source.stem}.s"
    elif not output.is_absolute():
        output = (Path.cwd() / output).resolve()
    output.parent.mkdir(parents=True, exist_ok=True)

    command = [str(compiler), "--debug", "--output", str(output), str(source)]
    print(f"Compiling {source.relative_to(ROOT)} with --debug")
    print(f"Assembly output: {output}")
    print("Command:", " ".join(command))
    return subprocess.run(command, cwd=ROOT, check=False).returncode


if __name__ == "__main__":
    raise SystemExit(main())
