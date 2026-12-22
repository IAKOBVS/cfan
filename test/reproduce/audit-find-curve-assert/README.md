# audit-find-curve-assert - release build silently ignores a missing curve file

## Finding

`90c3b97` replaced the always-on `assert()` calls in `find_curve()` with
`CFAN_ASSERT()`. `CFAN_ASSERT` expands to `((void)0)` unless `ENABLE_ASSERTS`
is defined (`macros.h:79-83`), and asserts are opt-in for debug/test builds
only. In a release build, a failed `open()` of `CFAN_PATH/curve` is therefore
ignored: `c_read_line(-1, ...)` returns -1, `close(-1)` is ignored, and
`cfan-print` prints the *default* curve as if the file had said so, exiting 0.

This is a runtime I/O failure, not an internal invariant, so gating it behind
`ENABLE_ASSERTS` silently changes behaviour.

## Location

- `cfan-print.c:108-122` - `find_curve()` (`CFAN_ASSERT(fd != -1)`,
  `CFAN_ASSERT(0)` on read/close failure).
- `macros.h:79-83` - `CFAN_ASSERT` is a no-op without `ENABLE_ASSERTS`.
- Introduced by `90c3b97` (2026-12-21, "test: expand coverage and
  assertion-gating checks"). Before it, `9ade0c2` used plain `assert()`.

## Expected vs actual

| build | expected | actual |
|---|---|---|
| release (no `ENABLE_ASSERTS`) | diagnostic + failure when `/tmp/.../curve` is missing | prints default curve, exit 0 |
| assert (`-DENABLE_ASSERTS`) | abort | abort (`SIGABRT`) |

## Exact command

```sh
test/reproduce/audit-find-curve-assert/repro.sh
```

The script requires the test overlay (`python3 build.py test`) so `CFAN_PATH`
points at `/tmp/opencode/cfan-test-runtime` (no curve file), compiles
`cfan-print.c` as a release build, and runs it. For the contrast:

```sh
cc -std=gnu11 -Wall -Wextra -I lib -DENABLE_ASSERTS \
  -include /tmp/opencode/cfan-test-overlay/config.h cfan-print.c \
  -o /tmp/opencode/cfan-audit/cfan-print-assert
/tmp/opencode/cfan-audit/cfan-print-assert >/dev/null; echo "exit=$?"
```

## Observed output

Before the fix:

```
release build exit=0 (expected: abort when the curve file is missing)
```

After the fix:

```
cfan-print: can't open /tmp/opencode/cfan-test-runtime/curve: No such file or directory.
release build exit=1
```

Assert-enabled build:

```
cfan-print-assert: cfan-print.c:111: find_curve: Assertion `fd != -1' failed.
exit=134
```

## Reproducibility

Always (deterministic), as long as the curve file is absent from the overlay
runtime dir.

## Suggested fix direction (no code changed)

- Handle I/O errors explicitly (`fprintf` + non-zero exit, or a hard
  always-on check) instead of `CFAN_ASSERT`; keep `CFAN_ASSERT` for internal
  invariants. `c_mode_setup()`'s `CFAN_ASSERT(errno == EEXIST)` after `mkdir`
  is the same class of release-only silent continuation.
