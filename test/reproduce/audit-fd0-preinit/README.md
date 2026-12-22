# audit-fd0-preinit - `c_cleanup()` before `c_init()` closes stdin

## Finding

`c_temp_fds`/`c_fan_fds` are static arrays, so they start as all-zero. The
`!= -1` guards in `c_cleanup()` treat fd 0 as a *valid, opened* descriptor:
cleanup `pwrite()`s `FANSPEED_DEFAULT` to stdin and then `close()`s fd 0 once
per table entry. This path is reachable when `c_exit()` runs before `c_init()`
(e.g. `c_mode_setup()` fails while writing/chmodding the curve file after the
lock was created, `cfan.c:509-521`).

## Location

- `cfan.c:571-599` - `c_cleanup()` guards only against `-1`.
- `cfan.c:781-782` - `c_init()` is what finally fills the arrays with `-1`.
- Introduced by `1a5c09a` ("optimize fd reuse [AI]", 2026-06-25), which removed
  the per-fd `!= -1` guards around `close()`/`pwrite()`.
- `5e5cceb` ("fix uninitialized fd bug [AI]", 2026-07-06) re-added sentinels but
  only *inside* `c_init()`, so the pre-init path is still broken.

## Expected vs actual

| | expected | actual |
|---|---|---|
| stdin after pre-init `c_cleanup()` | still open (`F_GETFD` = 0) | closed (`F_GETFD` = -1, `EBADF`) |
| writes performed | none | `pwrite(0, "60\n", ...)` attempted, then `close(0)` x `LEN(c_fan_fds)+LEN(c_temp_fds)` |

## Exact command

The test overlay must exist (`python3 build.py test` generates it):

```sh
ulimit -c 0
cc -std=gnu11 -Wall -Wextra -I /tmp/opencode/cfan-test-overlay -I lib \
  test/reproduce/audit-fd0-preinit/repro.c -o /tmp/opencode/cfan-audit/fd0-preinit
/tmp/opencode/cfan-audit/fd0-preinit; echo "exit=$?"
```

## Observed output

Before the fix:

```
pre-init fd arrays: fan[0]=0 temp[0]=0
stdin F_GETFD: before=0 after=-1 (errno=9: Bad file descriptor)
```

After the fix (`c_fds_reset()` in `main()`; the repro performs the same reset):

```
pre-init fd arrays: fan[0]=-1 temp[0]=-1
stdin F_GETFD: before=0 after=0
```

Exit status 0 now means "fixed" (stdin still open), 1 means the bug is
present.

## Reproducibility

Always (deterministic). The harness redirects the fan-enable paths to a
private temp directory so no sysfs file is written.

## Suggested fix direction (no code changed)

- Declare the arrays initialized to `-1` (or `memset` them in `main()` before
  any path that can call `c_exit()`), and/or
- have `c_cleanup()` skip descriptors that are not open (`fcntl(fd, F_GETFD)`
  check) rather than trusting a `!= -1` sentinel.
