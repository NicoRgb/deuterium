# deuterium

A modular C compiler built from scratch as a hobby project and for the means of learning.

## Build

Requirements: CMake 3.21 or newer, Ninja, and a C11 compiler such as GCC or Clang.

```sh
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

The compiler is written in GNU C11. The native executable is available at `build/debug/deuterium`.
For a Make based workflow, `make`, `make test`, and `make clean` are also available.

## Project layout

- `common` contains shared utilities.
- `ir` contains the high-level IR, SSA pass, and IR printer.
- `frontend` contains the lexer, parser, AST, semantic analysis, and lowering to IR. Its public
  headers are under `frontend/include/deuterium/frontend`.
- `targets/x86_64` contains the x86-64 assembly generator.
- `cli` contains the command-line driver and argument handling.
- `tests` contains the unit test program.

The frontend, IR, and x86-64 target are separate CMake libraries, so other tools can use those
parts directly when needed.

## Command line

```sh
deuterium [options] <source.c>...
```

The compiler writes assembly to `a.out` by default. Use `-o FILE` or `--output FILE` to choose
another destination, or pass `-o -` to write assembly to standard output. Multiple input files
are compiled into one output stream. Diagnostics and progress messages go to standard error.

Use `-v` or `--verbose` to show compilation phases, `--debug` for syntax trees, symbol tables,
high-level IR, and detailed phase traces, and `-q` or `--quiet` to show errors only.
`--log-level` accepts `quiet`, `normal`, `verbose`, or `debug`. `--help` and `--version` print
command information and exit.

## Cross compilation

The `linux-aarch64` preset cross compiles the compiler for 64-bit ARM Linux. Install the GNU
AArch64 cross compiler (for example, `gcc-aarch64-linux-gnu` on Debian or Ubuntu), then run:

```sh
cmake --preset linux-aarch64
cmake --build --preset linux-aarch64
```

The generated executable is in `build/linux-aarch64/deuterium`. Cross-built tests are compiled
but should be run on the target system. To use a different target, pass a CMake toolchain file
with `-DCMAKE_TOOLCHAIN_FILE=/path/to/toolchain.cmake`; the toolchain file should define the
target system and cross compiler. Keep each target in a separate build directory.

## clangd and formatting

The root `.clangd` configuration uses the compile database produced by the `debug` preset.
Configure that preset before opening the project with clangd so it can resolve the project's
include paths and compiler flags. Cross builds produce their own database in
`build/linux-aarch64/compile_commands.json`.

The `.clang-format` file follows the source style: four spaces, Allman braces, right-aligned
pointers, and a 120-column limit. Run `clang-format -i` on the files you change.

## Tests

The test executable reports each case and returns a failing exit code when any assertion fails.
Tests cover lexer token classes, boundaries, positions, whitespace, diagnostics, token stream
lookahead/checkpoints, hash table operations, command-line parsing, and end-to-end CLI help,
version, and compilation behavior.

## License

This project is currently licensed under the **MIT License**. See [`LICENSE`](LICENSE) for details.
