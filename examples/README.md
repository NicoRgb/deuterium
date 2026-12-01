# Examples

These examples stay within the part of the compiler that currently generates
assembly: functions that return integer constants. `multiple_functions.c`
shows multiple function definitions, and `parameter_unused.c` shows a function
parameter that does not affect the result.

Use `python3 scripts/compile_examples.py` to choose an example from a numbered
menu, or pass its filename without the `.c` suffix:

```sh
python3 scripts/compile_examples.py --example return_42
```

The script always enables compiler debug output and writes assembly to
`build/examples/<example>.s` by default.
