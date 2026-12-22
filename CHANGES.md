# Changelog

## 2026-12-22 14:10

### GPU wait runs before fans switch to manual (F6)

- **`table-temp.def.h`**: `c_gpu_bfs_init` now precedes `c_init` in
  `c_table_fn_init`. The GPU source can wait up to 9 s for nvspeed at startup;
  running it while the kernel still owns the fans keeps them regulated instead
  of freezing them at the last PWM value in manual mode.
- **`test/unit/cfan/cfan/c_inits_gpu_wait_before_manual`**: new contract -
  during a forced GPU-wait retry the fan enable file must still be in auto
  mode.

## 2026-12-22 14:07

### `c_mode_setup()` refuses a symlinked runtime directory (F5)

- **`cfan.c`**: after `mkdir`, `CFAN_PATH` is `lstat`ed and must be a real
  directory - a planted symlink is refused instead of followed. The lock and
  curve files are opened with `O_NOFOLLOW`, and the curve mode is set with
  `fchmod` on the opened fd instead of `chmod` on the path. `c_mode_cleanup`
  only unlinks when `CFAN_PATH` is still a real directory.
- **`test/unit/cfan/cfan/c_mode_setup_symlink`**: new contract - a symlink at
  `CFAN_PATH` makes setup exit failure and leaves no lock/curve file in the
  target directory.
- **`test/include/harness.h`**, **`tooling/config.py`**: new `fchmod`
  interposition (`--wrap=fchmod`) so the curve-chmod failure arm stays
  testable; **`c_mode_setup`** uses it.

## 2026-12-22 13:59

### `c_mode_setup()` takes over a stale lock (F9)

- **`cfan.c`**: the single-instance lock is now an advisory `flock` held for
  the process lifetime instead of bare `O_EXCL` file existence. A lock file
  left behind by a `SIGKILL`ed instance no longer blocks startup forever; a
  live instance still makes a second one exit with "another instance is
  already running".
- **`test/unit/cfan/cfan/c_mode_setup_stale_lock`**: new contract - a
  pre-created lock file with no owner is taken over, and the takeover does
  not print the running-instance message.

## 2026-12-22 13:16

### `c_speed_get()` clamps to the active curve length (B2)

- **`cfan.c`**: new `temptospeed_len` companion to `temptospeed`, updated next
  to every `temptospeed` assignment in `main()` (`--medium`/`--high`).
  `c_speed_get()` clamps against it instead of
  `LEN(c_table_temptospeed_med)`, so a shorter active table can no longer be
  indexed out of bounds.
- `test/reproduce/audit-speed-curve-len` sets the length and now expects the
  one-entry curve's value instead of `SIGSEGV`.

## 2026-12-22 13:14

### `find_curve()` reports I/O errors in release builds (B1)

- **`cfan-print.c`**: a missing/unreadable curve file is no longer hidden
  behind `CFAN_ASSERT` (a no-op without `ENABLE_ASSERTS`). Open, read, and
  close failures now print a diagnostic and exit `EXIT_FAILURE` instead of
  printing the default curve and exiting 0.
- **`find_curve` contract**: expects `EXIT_FAILURE` instead of `SIGABRT`.

## 2026-12-22 13:12

### `c_cleanup()` before `c_init()` no longer touches stdin (F1/A1)

- **`cfan.c`**: new `c_fds_reset()` fills `c_temp_fds`/`c_fan_fds` with the
  `-1` sentinel. `main()` calls it before `c_mode_setup()`, which can fail into
  `c_exit()`/`c_cleanup()` while the static arrays still read as zero (fd 0).
  `c_init()` reuses the helper.
- `test/reproduce/audit-fd0-preinit` now models that reset and expects stdin
  to stay open.

## 2026-12-21 23:57

### Coverage filter for gpu-nvidia.h; BFS-corruption and embedded-NUL contracts

- **`tooling/commands.py`**: added `gpu-nvidia.h` to `_COVERAGE_FILTERS` so
  `coverage` reports it.
- **`test/unit/cfan/cfan/c_temp_gpu_bfs_get`**: a full-size counter with a
  corrupted magic and a truncated counter both make `c_temp_gpu_bfs_get`
  return `(unsigned int)-1`; the missing-counter case still does too.
- **`test/unit/path/path/u_stpcpy_len`**: an embedded NUL copies all `n`
  bytes and terminates at `dst+n`.
- **`AGENTS.md`**: contract count corrected from 47 to 50.
- `python3 build.py check` passes: 50/50 contracts in 9 groups.

## 2026-12-21 23:40

### Standalone reproductions for improvement-plan findings F2, F3, F4, F8

- **`test/reproduce/F2-step-underflow/`**, **`F3-pwm-parse/`**,
  **`F4-temp-parse/`**, **`F8-to-pwm-uchar/`**: new standalone repro programs
  and READMEs (finding, file:line, expected vs actual, command, output,
  root cause, reproducibility, fix direction). Not wired into the default
  suite or the generated runners.
- Observed: `c_step_get` ramp-down underflows to 4294967291; PWM lines
  `"1234"`/`"abc"`/`"-1"` parse as 1/5451/4294967267; temperature `"-5000"`
  parses as 4294967271 and `"5500"` as 5; `TO_PWM(20)` is 510 and truncates
  to 254 in the `unsigned char` curve table.
- `python3 build.py check` still passes.

## 2026-12-21 14:25

### Coverage includes integration suites; remaining assert arms audited

- **`tooling/commands.py`**: `coverage` now builds and runs the integration
  binaries as well as the unit ones (forked children inherit `GCOV_PREFIX`,
  and `run_child` already uses `exit()` under `CFAN_COVERAGE`). A new
  `CFAN_COVERAGE_SCOPE` environment variable (`all` default, `unit`,
  `integration`) allows measuring each suite separately. Exempted the
  `spec_CFAN_ASSERT` macro anchor like the other macro-only anchors.
- **`test/include/harness.h`**: added an optional `wrap_open_hook` invoked
  after a successful wrapped `open()`; reset by `clear_wrappers()`.
- **`test/unit/cfan/cfan/c_init`**: new child nulls `c_table_fans[0]` through
  the open hook to cover the fan-table assert arm.
- **`test/integration/cfan/cfan/integration_init_cleanup`**: new contract for
  the `c_mode_setup` → `c_init` → `c_cleanup` flow, temp-open retry, and the
  fatal fan-open path.

Measured with `python3 build.py coverage` (production filters):
unit 99.0% lines / 93.1% branches, integration 65.1% / 43.8%,
combined 99.0% / 93.1%. The remaining 29 branches are assert-failure arms
that are unreachable under the current configuration (curve values are
`unsigned char`, fd/path invariants are established immediately before each
check, `c_speeds_set` aborts instead of returning `-1`, and the single temp
table entry cannot be NULL before `c_paths_sysfs_resolve` dereferences it).

## 2026-12-20 23:25

### Asserts gated on ENABLE_ASSERTS alone; NDEBUG removed

- **`macros.h`**: `CFAN_ASSERT(cond)` now depends only on `ENABLE_ASSERTS`:
  `#if defined(ENABLE_ASSERTS)` expands to `assert(cond)`, otherwise to
  `((void)0)`. `NDEBUG` is no longer referenced by the wrapper.
- **`tooling/config.py`**: Dropped `-DNDEBUG` from release `BASE_CFLAGS`. The
  default build defines no assert macro, so asserts stay off; nothing replaces
  it with `-UNDEBUG`.
- **`tooling/ninja.py`**: `assertcflags` is now `cflags + -DENABLE_ASSERTS`
  (no `-DNDEBUG` filtering). Only debug and test/coverage/sanitizer compiles
  use it.

Flag matrix: release `cflags` = no assert macro (asserts off); debug and test
`assertcflags` = `-DENABLE_ASSERTS` (asserts on).

Verified: preprocess probe expands `CFAN_ASSERT(x > 0)` to `((void)0)` by
default and to the `__assert_fail` form with `-DENABLE_ASSERTS`; `nm cfan.o`
and `nm cfan-print.o` have no `__assert_fail`, while `cfan-debug.o` and the cfan
test objects do; `python3 build.py check` passes 49/49 contracts in 9 groups.

## 2026-12-20 23:06

### Asserts are opt-in for test builds, always off in release

- **`macros.h`**: `CFAN_ASSERT(cond)` now expands to `assert(cond)` only when
  `ENABLE_ASSERTS` is defined and `NDEBUG` is not; otherwise it expands to
  `((void)0)` and cond is not evaluated.
- **`tooling/ninja.py`**: Derives `assertcflags` (release `cflags` without
  `-DNDEBUG`, plus `-DENABLE_ASSERTS`) and uses it for the debug rule and every
  test compile. Removed the `-UNDEBUG` flags from the debug command and test
  `testcppflags`.
- **`tooling/config.py`**: Release `BASE_CFLAGS` keeps `-DNDEBUG`, so release
  builds always compile asserts out. Coverage and sanitizer builds use the test
  rule, so they also get `-DENABLE_ASSERTS`.

Verified: `python3 build.py check` passes 49/49 contracts in 9 groups;
`build.ninja` has `-DNDEBUG` in `cflags`, `-DENABLE_ASSERTS` in `assertcflags`
(debug/test), and no `-UNDEBUG`; `nm cfan.o` has no `__assert_fail`, while
`nm cfan-debug.o` and the cfan test object do.

## 2026-12-20 22:30

### CFAN_ASSERT wrapper replaces bare assert()

- **`macros.h`**: Added `CFAN_ASSERT(cond)` with a Doxygen contract. It expands
  to `((void)0)` when `NDEBUG` is defined (cond is not evaluated), otherwise
  evaluates cond exactly once via `assert(cond)`; failure reports
  file:line:function and the failed expression to stderr, then aborts.
- **`cfan.c`, `cfan-print.c`, `temp.h`, `step.h`**: Converted all 62 bare
  `assert()` call sites to `CFAN_ASSERT()` and dropped their direct
  `<assert.h>` includes (the wrapper owns the include); `cfan-print.c` now
  includes `macros.h` explicitly.
- **NDEBUG wiring** (unchanged): release `cflags` define `-DNDEBUG`; the debug
  rule and every test `testcppflags` append `-UNDEBUG`.

Verified: `python3 build.py check` passes 49/49 contracts in 9 groups with no
assert firing; `build.ninja` shows `-DNDEBUG` in `cflags` and `-UNDEBUG` for
debug/tests; `nm cfan.o` has no assert symbols while `nm cfan-debug.o` and the
test objects reference `__assert_fail`; a probe confirmed debug evaluates cond
once, release zero times, and a failing condition aborts with
`file:line: function: Assertion 'expr' failed.`

## 2026-12-20 21:48

### Debug asserts in the hot logic, disabled in release

- **`cfan.c`**: Added assert() checks for preconditions, postconditions, and
  invariants in `c_temp_sysfs_max_get`, `c_gpu_bfs_init`,
  `c_temp_gpu_bfs_get`, `c_temp_max_get`, `c_gets_len`, `c_fanspeed_get`,
  `c_fanspeed_max_get`, `c_puts_len`, `c_speeds_write`, `c_speeds_set`,
  `c_mode_setup`, `c_cleanup`, `c_init`, `c_fans_enable`, `c_speed_get`,
  `c_mainloop`, and `c_inits` (fd sentinels, path/callback non-NULL, curve
  index bounds, 0-255 speed domain, stale-counter state).
- **`temp.h` / `step.h`**: Assert fd >= -1 and read-length bounds in
  `c_temp_fd_get`; assert the speed domain, non-NULL output pointer, and
  filtered temperature sentinel in `c_step_get`.
- **`tooling/config.py`**: `BASE_CFLAGS` now defines `NDEBUG`, so release
  objects compile asserts out.
- **`tooling/ninja.py`**: Test compiles add `-UNDEBUG` to `testcppflags`, and
  the debug rule appends `-UNDEBUG` after `$cflags`, keeping asserts enabled
  in test and debug builds.
- **`cfan-print.c`**: Replaced the side-effecting `assert(close(fd) != -1)`
  with a real `close()` guarded by `assert(0)`, so release builds still close
  the descriptor now that asserts compile out.

Verified: `python3 build.py check` passes 49/49 contracts in 9 groups;
`build.ninja` shows `-DNDEBUG` in `cflags` and `-UNDEBUG` in the debug command
and every test `testcppflags`.

## 2026-12-20 16:37

### Scope gcov artifacts into .coverage/

- **`tooling/ninja.py`**: `write_build_file` takes an optional `outdir` and prefixes every object, binary, and default target with it.
- **`tooling/commands.py`**: `coverage` builds the unit binaries into `.coverage/`, runs them with `GCOV_PREFIX`/`GCOV_PREFIX_STRIP` so `.gcda` files land there too, and sweeps stale root-level gcov files. `clean` removes `.coverage/` and any root-level `*.gcda`/`*.gcno`/`*.gcov`.
- **`.gitignore`**: Ignores `/.coverage/` and `*.gcov`.

Verified: `python3 build.py coverage` reports 98.9% lines / 97.5% branches and leaves no gcov files in the repo root; `python3 build.py check` passes.

## 2026-12-20 14:04

### Coverage command and branch-coverage test closures

- **`tooling/commands.py`**: Added `coverage` (GCC `--coverage`, `-O0`,
  dropping LTO/analyzer/march=native), which builds only the unit binaries,
  runs them, and reports gcovr line+branch coverage filtered to `cfan.c`,
  `cfan-print.c`, `curve.c`, `path.h`, `step.h`, `temp.h`, and `util.h`.
- **`tooling/overlay.py`**: The coverage overlay drops `__always_inline` so
  each helper is measured once per translation unit instead of once per call
  site.
- **`tooling/config.py` / `test/include/harness.h`**: Added fault injection for
  `close`, `chmod`, `mkdir`, `malloc`, and `regcomp`; forked children now flush
  gcov data on normal exit and on abort during coverage runs.
- **Tests**: Closed the remaining reachable branches (child exit/abort paths,
  error paths with and without `errno`, close failures, duplicate curve
  points, and the non-medium/high curve setup path).

Verified: `python3 build.py coverage` reports 98.9% lines / 97.5% branches;
the only remaining gaps are unreachable defensive code. `check`,
`check-legacy-nvml`, and `spec-check` pass.

## 2026-12-18 00:26

### binaryfs heartbeat and startup wait for nvspeed

- **`cfan.c` `c_gpu_bfs_init()`**: After opening the counter, retries the
  non-blocking read for up to 10 attempts one `INTERVAL_UPDATE` apart (the same
  grace `c_init` gives sysfs sensors). It returns without the GPU source if
  nvspeed never appears; it never terminates the process for a missing counter.
- **`cfan.c` `c_temp_gpu_bfs_get()`**: Uses `bfs_read_weak_seq()`. An unchanged
  seq for `CFAN_GPU_BFS_STALE_TICKS` reads means nvspeed stopped or hung, and
  the source is treated as unavailable until a new write.
- **`config.def.h` / `config.h`**: Added `CFAN_GPU_BFS_STALE_TICKS` (default 3).
- **`test/include/harness.h`**: Suppresses real sleeps while the fixture runs
  the startup wait.
- **Tests**: `c_gpu_bfs_init` covers ten attempts (nine sleeps) without
  nvspeed and zero sleeps when it is available; `c_temp_gpu_bfs_get` covers
  the heartbeat grace, stale rejection, and recovery after a new write.

Verified: `python3 build.py check` and `check-legacy-nvml` 49/49 contracts in
9 groups; `spec-check` passes.

## 2026-12-17 23:56

### binaryfs handle hardening follow-up

`../binaryfs/binaryfs.h` now retries `EINTR`, preserves `errno` across successful calls, refuses to reopen an already-open handle (`-EBUSY`), and requires handles to be zero-initialised.

- **`cfan.c` `c_gpu_bfs_init()`**: Ignores `-EBUSY`, making the init hook idempotent (the test harness runs init callbacks more than once).
- **`test/include/harness.h`**: Zero-initialises the local binaryfs writer and closes/reopens the reader handle in `fixture_reset`.
- **`test/unit/cfan/cfan/c_gpu_bfs_init`**: Closes the handle before testing a fresh init.

Verified: `python3 build.py check` and `check-legacy-nvml` 49/49 contracts; `spec-check` passes.

## 2026-12-17 23:31

### Regression coverage for the binaryfs GPU temperature source

- **`test/unit/cfan/cfan/c_temp_max_get/c_temp_max_get.c`**: The binaryfs GPU
  source participates in the maximum (90 beats the NVML fixture's 72), and a
  missing counter falls back to the other sources (72).
- **`test/unit/cfan/cfan/c_temp_gpu_bfs_get/c_temp_gpu_bfs_get.c`**: Zero
  degrees is accepted as a valid reading.

Verified: `python3 build.py check` and `check-legacy-nvml` 49/49 contracts in
9 groups; `spec-check` passes.

## 2026-12-17 22:38

### GPU temperature source now uses binaryfs by default

nvspeed publishes the max GPU temperature (whole degrees Celsius) as an
`int64_t` counter through `../binaryfs/binaryfs.h`; cfan reads it with
`bfs_read_weak()`, which never blocks. The legacy millidegree text file source
is kept behind `CFAN_TEMP_GPU_BFS 0`.

- **`config.def.h` / `config.h`**: Added `CFAN_TEMP_GPU_BFS` (default `1`),
  `CFAN_GPU_BFS_PATH "/tmp/nvspeed/temp.bfs"`, and
  `CFAN_GPU_TEMP_FILE "/tmp/nvspeed/temp"`.
- **`cfan.c` / `cfan.h`**: Added `c_gpu_bfs_init()` (path setup) and
  `c_temp_gpu_bfs_get()` (weak read, rejecting negative and out-of-curve
  values); `c_cleanup()` unmaps the reader. No retry or sleep is involved:
  an absent nvspeed just yields `(unsigned int)-1` for that source.
- **`table-temp.def.h` / `table-temp.h`**: The text path is only in
  `c_table_temps[]` when binaryfs is disabled; the binaryfs callbacks are
  wired through `c_table_fn_temps[]` / `c_table_fn_init[]` when enabled.
- **`tooling/config.py`, `config.def.mk`**: `-I../binaryfs` is part of
  `CPPFLAGS` (and now merged from `config.mk`); `binaryfs.h` is copied into the
  test overlay. **`tooling/overlay.py`**: rewrites the counter paths for tests.
- **Tests**: `harness.h` resets/reinitializes the bfs reader and gained a
  counter helper; new contracts cover `c_gpu_bfs_init` and
  `c_temp_gpu_bfs_get` (missing counter, valid value, negative, out-of-range,
  last index); `c_temp_max_get` now overrides every source regardless of table
  length.

Verified: `python3 build.py check` and `check-legacy-nvml` 49/49 contracts in
9 groups; `spec-check` 77 anchors/49 contracts.

## 2026-12-17 22:35

### Fixed three reported cfan.c defects

- **`cfan.c` `c_cleanup()`**: Cleanup is now best-effort and cannot recurse. Extracted `c_speeds_write()` (same formatting/writes as `c_speeds_set()` but returns -1 instead of calling `DIE_GRACEFUL`), used it for the default-speed write, and ignored enable-write failures. Previously a persistent fan/enable write failure ran `DIE_GRACEFUL → c_exit → c_cleanup` until stack overflow (SIGSEGV). Auto mode is still restored when possible and lock/curve files are always removed.
- **`cfan.c` `c_speed_get()`**: Clamps temperatures at or above `LEN(c_table_temptospeed_med)` to the last curve entry, preventing an out-of-bounds read on malformed sysfs values (e.g. 999000 millidegrees → 999). Behavior for 0-119 is unchanged.
- **`cfan.c` `c_init()`**: Clears `c_temp_fds`/`c_fan_fds` with `memset(..., -1, sizeof(...))` instead of passing `LEN(...)` as a byte count.
- **Regression tests**: `c_cleanup` now covers persistent speed-write and enable-write failures in forked children (no recursion, auto mode restored when possible, lock/curve files removed); `c_speed_get` covers the first out-of-range value and 999 using a padded curve; `c_init` captures sentinel state during open retries through a new `wrap_nanosleep_hook` harness hook and asserts both fd arrays were fully initialized to -1.
- **Verification**: `python3 build.py check` and `check-legacy-nvml` 49/49 contracts in 9 groups; `spec-check` 77 anchors/49 contracts.

## 2026-12-17 21:09

### Test-suite hardening (tests only; no production code changed)

- **`test/include/harness.h`**: Added `fixture_lock()` (flock on `/tmp/opencode/cfan-test.lock`) so concurrent suite invocations cannot race on shared `/tmp/opencode` fixtures/runtime; forked children inherit the lock. Added short-write injection (`inject_{write,pwrite}_mode == 3`). Fixed `TEST()` reporting: it no longer prints `PASS` for a contract whose checks failed, and per-contract failures are collapsed so the summary cannot underflow (previously `Result: 4294967292/2 passed`).
- **Host-dependent assumptions removed**: `c_temp_sysfs_max_get`, `c_fanspeed_max_get`, `c_fans_enable`, and `c_cleanup` no longer index `c_temp_fds[1]`, `fan_paths[1..3]`, or `c_table_fans_enable[2]` unconditionally; they guard with `LEN(...)` and were verified against a 1-sensor/1-fan configuration.
- **New/strengthened coverage**: `c_write_full`/`c_pwrite_full` short-write retries; `c_read_line` truncation and unreadable fd; `c_read_line_at` empty file and unreadable fd; `c_temp_fd_get` EINTR retry and unreadable fd; `c_gets_len` read error; `c_putchar` write failure (`/dev/full`); `c_puts_len` `O_EXCL` on existing file; `c_init` fan-open failure; `c_cleanup` temp-fd close; `c_mode_setup` default curve and lock/curve file modes; `c_inits` exact callback count; `c_mainloop` all-temperature failure; `c_temp_max_get` zero-temperature boundary; `c_sig_handler` real signal delivery; `cfan` no-option default path; `curve_interpolate` exact linear midpoint; `find_curve` empty-file fallback; `print_table` mid-scale marker; `USE_NVML_DEVICEGETTEMPERATUREV` now asserts which API `nv_nvmlDeviceGetTemperature` actually calls instead of comparing the macro to itself; integration checks now loop over all fans.
- **Findings (reported, not fixed)**: (1) a persistent fan/enable write failure inside `c_cleanup()` recurses `c_cleanup → DIE_GRACEFUL → c_exit → c_cleanup` until stack overflow (observed SIGSEGV, not SIGABRT); (2) `c_speed_get()` indexes the active curve unchecked, so a malformed sysfs value > curve length (e.g. `999000` millidegrees parses as 999) is an out-of-bounds read in `c_mainloop`; (3) `c_init()` clears fd arrays with `memset(c_temp_fds, -1, LEN(c_temp_fds))` (byte count, not `sizeof`), which is incorrect although the following open loop currently overwrites every entry.
- **Verification**: `python3 build.py check` and `check-legacy-nvml` 47/47 contracts in 9 groups; `spec-check` 74 anchors/47 contracts.

## 2026-12-17 19:33

### Removed the CPU-temp tmpfs output feature

- **`config.def.h` / `config.h`**: Dropped `CFAN_PRINT_TEMP_CPU` and `CFAN_FILE_TEMP_CPU` (and the matching `spec_config_paths` doc lines in `config.h`).
- **`cfan.c`**: Removed `global_fd_temp_cpu`, `global_temp_cpu_old_sz`, `global_temp_cpu_max`, `c_temp_cpu_init()`, `c_temp_write()`, the `#if CFAN_PRINT_TEMP_CPU` blocks in `c_temp_sysfs_max_get()` and `c_mainloop()`, and the `c_temp_cpu_init()` call. `c_temp_fd_get()` is unchanged and still used.
- **`test/include/harness.h`**: Stopped unlinking the temp output file in `remove_runtime()` and stopped resetting the removed globals.
- **`test/unit/cfan/cfan/c_temp_sysfs_max_get`, `c_mainloop`, `test/integration/cfan/cfan/integration_sysfs_curve_pwm`**: Dropped assertions on the removed CPU temp output file/globals.
- **`test/unit/cfan/cfan/c_temp_cpu_init`, `c_temp_write`**: Kept the contract slots as guards that fail if `CFAN_FILE_TEMP_CPU` is redefined (no untracked test files were deleted).
- **`.gitignore`**: Added `cfan-test-*` and `compile_commands.json` build artifacts.
- **Verification**: `python3 build.py check` and `check-legacy-nvml` 47/47 contracts in 9 groups; strict mypy clean; `spec-check` 74 anchors/47 contracts; `build` clean except the pre-existing unused-function warnings (`gpu-nvidia.h`).

## 2026-12-17 18:43

### Fixed lint regressions from the contract-test migration (`wip: ?`)

- **`tooling/ninja.py` `_paths()`**: Widened the parameter to `Iterable[str | Path]`; the phony `cfan-test`/`cfan-test-legacy-nvml` targets pass binary names (`str`) while header dependencies pass `Path`. Fixes two strict-mypy `arg-type` errors.
- **`tooling/overlay.py` `group_contracts()`**: Replaced the `sorted(..., key=lambda)` with a typed `_by_name()` helper so strict mypy does not infer `Callable[[Any], Any]`.
- **`tooling/commands.py` `spec_check()`**: Use `finditer()` + `group()` instead of `findall()` for the `_CONTRACT`/`_SPEC_TOKEN` patterns; typeshed types `findall()` as `list[Any]`, which strict mypy rejects.
- **`tooling/config.py` `load_config()`**: Annotated `cflags` as `tuple[str, ...]` to fix the assignment error when the dev profile filters `BASE_CFLAGS` (pre-existing error, fixed to keep the gate green).
- **`test/include/harness.h`**: Added `TEST_UNUSED` (via `HAS_ATTRIBUTE(unused)`) to helpers that are only used by some contract groups, and changed `wrap_nanosleep_flag` to `volatile sig_atomic_t *` to match `c_sig_caught` and drop the `-Wdiscarded-qualifiers` warning.
- **`test/include/fixture_cfan.h`**: Marked `setup_cleanup_state()` `TEST_UNUSED`.
- **`test/unit/cfan/cfan/main/main.c`**: Cast the string literals in the child `argv[]` arrays to `char *` (`-Wwrite-strings`).
- **`test/unit/path/path/path_sysfs_resolve/path_sysfs_resolve.c`**: Pass heap-owned copies of the fixture paths and free the result on every branch; `-fanalyzer` cannot see through the `--wrap` interposition and reported false `malloc-leak`/`free-of-non-heap` warnings.
- **Verification**: `python3 build.py check` and `check-legacy-nvml` 47/47 contracts in 9 groups; `python3 build.py all` clean except the pre-existing unused-function warnings (`cfan.c`, `gpu-nvidia.h`, `fake_nvml.h`); strict mypy clean; `spec-check` 77 anchors/47 contracts.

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
