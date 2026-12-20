# TODO: Signal Handling

Analysis of signal handling in `cfan.c` (current state as of 2026-07-05).

## Current implementation

- **Handler**: `c_sig_handler()` (`cfan.c:226-231`) — sets `volatile sig_atomic_t c_sig_caught = 1`. Trivially async-signal-safe.
- **Setup**: `c_sig_setup()` (`cfan.c:233-242`) — registers handler via `signal()` for `SIGTERM`, `SIGINT`, `SIGHUP`.
- **Check**: `c_mainloop()` (`cfan.c:311-338`) — polls `c_sig_caught` in the for-loop condition; exits cleanly to `c_cleanup()`.
- **Cleanup**: `c_cleanup()` (`cfan.c:201-217`) — sets safe fan speed, restores auto mode, closes fds, removes lock file.

## Issues

### 1. `signal()` vs `sigaction()`
`signal()` has undefined semantics on some historical Unix implementations (handler may reset to `SIG_DFL` after delivery). Modern Linux with glibc uses BSD semantics (no reset), but POSIX marks `signal()` as obsolescent. **Use `sigaction()` with `SA_RESTART`** for portable, well-defined behavior.

### 2. `nanosleep` interrupted without restart
If a signal arrives during `nanosleep()` in the main loop (`cfan.c:337`), the syscall returns early with `EINTR`. The code does not retry — it immediately loops back, potentially spinning faster than intended until the signal flag is set. Since `c_sig_caught` is set on the same signal, the loop exits on the next iteration, so the impact is minor. But using `SA_RESTART` in `sigaction()` would cause `nanosleep` to be automatically restarted, making the behavior cleaner.

### 3. No `SIGQUIT` handler
`SIGQUIT` (Ctrl+\) will terminate the process with a core dump (`SIG_DFL`). Consider either handling it (same as `SIGINT`) or documenting that it should not be used.

### 4. `SIGHUP` semantics could be more useful
`SIGHUP` currently triggers a clean exit. Conventionally, `SIGHUP` is used to re-read configuration. If re-reading the config on the fly is not feasible, the current behavior is acceptable but should be documented.

### 5. No signal masking during critical sections
The signal handler only sets a flag, so blocking signals during critical sections (e.g., `c_speeds_set()`) is not strictly necessary. But if `sigaction()` is adopted, consider whether any signals should be masked during the `for` loop.

## Recommended changes (in priority order)

1. **Replace `signal()` with `sigaction()` + `SA_RESTART`** for portability and automatic syscall restart.
2. **Add a comment** in `c_sig_setup()` explaining why `SA_RESTART` handles `nanosleep` EINTR.
3. **(Optional)** Replace `SIGHUP` exit with a config-reload mechanism, or document it.
4. **(Optional)** Handle `SIGQUIT` the same as `SIGINT`.
