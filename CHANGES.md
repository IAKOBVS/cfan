# Changelog

## 2026-11-27 23:13

### Test rigor phase: contracts, direct tests, and integration coverage

- **`TEST-PLAN.md`**: Added the required plan before changing tests; inventoried 40 functions (plus the `usage` string global), recorded the 42/42 baseline with only 8 directly tested functions, and specified harness/test designs.
- **`test.c`**: Expanded from 42 to 135 registered cases. The harness now compiles the real `cfan.c`, `cfan-print.c`, and `curve.c` through a generated overlay, with syscall wraps, child-process capture, injected NVML state, direct function tests, NVML variant tests, and two end-to-end integration cases.
- **`tests/fake_nvml.h`**: Added a test-only NVML shim so GPU paths run without CUDA hardware or NVML headers.
- **`Makefile`**: Generates the overlay under `/tmp/opencode`, adds `make check-legacy-nvml` for the legacy NVML API, and makes `test` a phony rebuild target so variant switches cannot reuse a stale binary.
- **Contracts**: Added/updated Doxygen contracts in `curve.c`, `gpu-nvidia.h`, `macros.h`, `step.h`, `util.h`, `temp.h`, `path.h`, `cfan.c`, and `cfan-print.c`. Corrected the `path.h` `u_stpcpy_len` postcondition, the `c_gets_len` note, and the `TO_PWM`/`USE_NVML_DEVICEGETTEMPERATUREV` contracts to match implementation.
- **Docs**: Corrected stale test counts in `AGENTS.md` and `CHANGES.md`.
- **Verification**: `make check` 135/135 passed; `make check-legacy-nvml` 135/135 passed; `make` succeeded with the four pre-existing unused-function warnings. No production logic was changed.

## 2026-11-22 22:45

### Removed precondition assert from c_temp_write

- **`cfan.c` `c_temp_write()`**: Dropped `assert(temp <= 999)`. Validity is guaranteed upstream (`global_temp_cpu_max` is only assigned from a successful read and the main loop aborts when all sensors fail), so the writer needs no runtime check. `c_utoa_le3_p()` still requires a 0-999 input by contract.

## 2026-11-22 22:43

### Removed sentinel guard from c_temp_write

- **`cfan.c` `c_temp_write()`**: Replaced the `temp == (unsigned int)-1` early return with `assert(temp <= 999)`. The sentinel cannot reach this function: `global_temp_cpu_max` is only assigned after the `-1` check in `c_temp_sysfs_max_get()` (`cfan.c:53`), and the main loop aborts when every sensor fails. The assert documents the precondition and catches future regressions instead of silently skipping a write.
- **`test.c`**: Removed the obsolete `test_temp_write_skip_sentinel` (it simulated the deleted guard rather than calling `c_temp_write`). `test_temp_max_skip_failure` still covers the source-side guarantee.

## 2026-11-22 22:39

### Handle partial reads and writes

- **`util.h`**: Added `c_read_line()`, `c_read_line_at()`, `c_write_full()` and `c_pwrite_full()`. They retry `EINTR`, loop over short reads/writes, advance the offset between chunks, NUL-terminate and strip newlines for line reads, and reject invalid fds. Error/EOF branches use `unlikely`; no `likely` on loop conditions. Existing `c_atou_le3`/`c_utoa_le3_p` are now `static ATTR_INLINE` so including `util.h` from other translation units does not trigger `-Wunused-function`.
- **`temp.h` `c_temp_fd_get()`**: Uses `c_read_line_at()`; guards `-1` and `read_sz <= 3` to avoid the `buf[-1]`/unsigned-underflow bugs on empty or truncated sysfs reads.
- **`cfan.c` `c_gets_len()`**: Uses `c_read_line()`; removes the `dst[-1]`/`dst[read_sz]` out-of-bounds paths. `c_fanspeed_get()` buffer grown to 8 bytes for content + NUL.
- **`cfan.c` `c_puts_len()`, `c_speeds_set()`, `c_temp_write()`**: Use `c_write_full()`/`c_pwrite_full()` so short writes are completed instead of being ignored or killing the daemon.
- **`cfan-print.c` `find_curve()`**: Uses `c_read_line()`; removes the unterminated-buffer `strchr`/`strcmp` risk.
- **`Makefile`**: Added `util.h` to `REQ` so edits to it rebuild `cfan` and `cfan-print`.
- **`test.c`**: Added 13 regression tests covering line reads (with/without newline, empty, bad fd, forced short read via `socketpair`, `pread` rewind), full writes (large buffer, forced short write via small `SO_SNDBUF`, bad fd), `pwrite` (contents/offset, bad fd), and truncated/empty temperature files. `fail()` now prints the failing check name. 42/42 tests pass.

## 2026-08-08 13:32

### Fixed garbage 'X95000' written to temp_cpu file on sensor read failure

- **`cfan.c` `c_temp_write()`**: Added a guard that skips the write when `temp == (unsigned int)-1` (the `c_temp_fd_get()` read-failure sentinel). `c_utoa_le3_p()` is only valid for 0-999; formatting `(unsigned int)-1` (4294967295) wrapped the char arithmetic and wrote `"X95000\n"` to the temp file.
- **`cfan.c` `c_temp_sysfs_max_get()`**: Moved the `global_temp_cpu_max = curr` assignment after the `-1` check, so a failed read no longer overwrites the last known CPU temp with the sentinel.
- **`getcpufile`**: On failure, now hints to `modprobe coretemp` / `systemctl start lm_sensors` and to regenerate `cpu.generated.h`.
- **`test.c`**: Added 3 tests (`test_temp_fd_get_err`, `test_temp_write_skip_sentinel`, `test_temp_max_skip_failure`) covering the read-failure sentinel and the two guards.

## 2026-07-06

### Fixed 'Bad file descriptor' crash on init failure

- **`cfan.c` `c_init()`**: Moved `c_fan_fds[i] = -1` initialization before temp sensor open loop. If a temp sensor failed to open, `c_cleanup()` was called while `c_fan_fds` was still zero-initialized (static storage) — the `== -1` guard didn't catch fd 0 (stdin), causing `pwrite(0, ...)` → EBADF.
- **`cfan.c` `c_init()`**: Fixed temp sensor retry loop — `DIE_GRACEFUL()` was called on the first failure (line 313 inside the `if (open fails)` block), making the 5-retry loop a no-op. Restructured to `for (;;)` with `break` on success and `DIE_GRACEFUL()` only after all retries exhausted.
- **`test.c`**: Added 5 tests (`test_fd_guard_zero_init`, `test_fd_guard_minus_one_init`, `test_fd_guard_mixed`, `test_fd_guard_all_valid`, `test_retry_loop_multiple_attempts`) covering the cleanup fd guard and retry loop patterns.

### Fixed O_CREAT missing mode argument

- **`cfan.c` `c_puts_len()`**: Added `mode_t mode` parameter to fix `O_CREAT` calls missing the required mode argument in `open()`. Without it, the created files had undefined permissions (e.g. setuid bit set, causing green `u` icon in lf file manager).
- **`cfan.c` `c_mode_setup()`**: Pass proper mode (`0600` for lock, `0644` for curve) to the updated `c_puts_len()` calls.
- **`cfan.c` `c_temp_cpu_init()`**: Added missing mode `0644` to the direct `open()` call with `O_CREAT`.

## 2026-07-04

### Fixed lock file cleanup

- **`macros.h`**: Changed `DIE()` macro from `abort()` to `c_exit(EXIT_FAILURE)` — ensures lock files are cleaned up on all assertion-failure exit paths.
- **`cfan.c` `c_mode_cleanup()`**: Made resilient by ignoring `unlink`/`rmdir` errors (`(void)`). No longer calls `exit()` on failure, so all files are attempted even if one fails.
- **`cfan.c` `c_mode_setup()`**: Changed `exit(EXIT_FAILURE)` to `c_exit(EXIT_FAILURE)` for curve file and chmod failures after lock creation — ensures lock file is cleaned up.
- **`cfan.c` `c_sig_setup()`**: Added `SIGHUP` handler alongside `SIGTERM`/`SIGINT`.
