# TEST-PLAN.md — cfan test rigor phase

> **Update (2026-12-17): binaryfs GPU temperature IPC.** The GPU temperature
> source is now the binaryfs counter written by nvspeed
> (`CFAN_GPU_BFS_PATH`, read with the non-blocking `bfs_read_weak`). New
> contracts: `c_gpu_bfs_init` (path setup through `c_table_fn_init`) and
> `c_temp_gpu_bfs_get` (missing counter → `-1`; 45 → 45; negative → `-1`;
> out-of-curve → `-1`; last index 119 → 119). The legacy text file source
> remains selectable with `CFAN_TEMP_GPU_BFS 0`. Suite: 50 contracts in 9
> groups (`check` and `check-legacy-nvml`).

Scope: test files/harnesses, comments/Doxygen, docs, and minimal `Makefile`
test-target edits only. No production logic changes, no commits.

Baseline: `make check` → 42/42 cases pass, but only 8 of 40 functions are
called directly (the 41st inventory function-like entry, `usage`, is a string
global). Three cases are pattern simulations (`test_temp_max_skip_failure`,
`test_fd_guard_*`, `test_retry_loop_multiple_attempts`). `curve.c` and
`gpu-nvidia.h` have no contracts and no tests.

## 1. Inventory and current status

Legend: **D** = direct call/assertion, **S** = surrogate pattern simulation,
**N** = no registered case.

### `util.h`
| Item | Line | Status |
|---|---|---|
| `c_read_line` | 33 | D (basic/no-newline/empty/bad-fd/partial/rewind) |
| `c_read_line_at` | 82 | D (rewind/bad-fd) |
| `c_write_full` | 130 | D (large/partial/bad-fd) |
| `c_pwrite_full` | 173 | D (content/bad-fd/zero) |
| `c_atou_le3` | 214 | D (1/2/3-digit/bounds) |
| `c_utoa_le3_p` | 247 | D (1/2/3-digit/bounds) |

### `step.h`, `temp.h`, `path.h`
| Item | Line | Status |
|---|---|---|
| `STEPUP_SPIKE` (macro) | 8 | N (no contract detail) |
| `c_step_get` | 32 | D (spike/hot-exceeded/high-temp/small-rise/rampdown/equal) |
| `c_temp_fd_get` | 27 | D (valid/no-newline/100/zero/bad-fd/short/empty) |
| `u_stpcpy_len` | 57 | N; contract note wrong (implementation always writes NUL) |
| `path_sysfs_resolve` | 93 | N |

### `cfan.c`
| Item | Line | Status |
|---|---|---|
| `c_temp_fds`, `c_fan_fds`, `c_sig_caught`, `c_sleeptime` | 25-28 | N (globals; no contracts) |
| `temptospeed` | 32 | N (global; no contract) |
| `global_fd_temp_cpu`, `global_temp_cpu_old_sz`, `global_temp_cpu_max` | 35-37 | N (globals; no contracts) |
| `c_temp_sysfs_max_get` | 59 | S (`test_temp_max_skip_failure` never calls it) |
| `c_temp_max_get` | 99 | N |
| `c_gets_len` | 140 | N; contract note says "not NUL-terminated" but `c_read_line` always NUL-terminates |
| `c_fanspeed_get` | 175 | N |
| `c_fanspeed_max_get` | 202 | N |
| `c_puts_len` | 241 | N |
| `c_putchar` | 276 | N |
| `PWM_ENABLE_*` enum | 282 | N (no contract) |
| `c_speeds_set` | 306 | N |
| `c_mode_setup` | 345 | N |
| `c_mode_cleanup` | 388 | N |
| `c_cleanup` | 414 | S (4 fd-guard simulations, no call) |
| `c_exit` | 456 | N |
| `c_sig_handler` | 481 | N |
| `c_sig_setup` | 505 | N |
| `c_paths_sysfs_resolve` | 534 | N |
| `c_fans_enable` | 584 | N |
| `c_init` | 609 | S (`test_retry_loop_multiple_attempts` simulates loop) |
| `c_speed_get` | 651 | N |
| `c_temp_write` | 680 | N |
| `c_temp_cpu_init` | 719 | N |
| `c_mainloop` | 752 | N |
| `c_inits` | 812 | N |
| `usage` | 821 | N (global; no contract) |
| `main` (cfan) | 852 | N |

### `cfan-print.c`
| Item | Line | Status |
|---|---|---|
| `table_len`, `FAN_CURVE_MEDIUM`, `FAN_CURVE_HIGH` | 9-11 | N (macros; no contracts) |
| `print_table` | 31 | N |
| `find_curve` | 101 | N |
| `main` (cfan-print) | 135 | N |

### `curve.c`
| Item | Line | Status |
|---|---|---|
| `TO_PWM` | 3 | N, no contract/test |
| `points_med` | 5 | N, no contract/test |
| `curve_interpolate` | 13 | N, no contract/test |

### `gpu-nvidia.h`
| Item | Line | Status |
|---|---|---|
| `NVML_HEADER` | 11 | N, no contract/test |
| `NV_DIE_GRACEFUL` | 24 | N, no contract/test |
| `USE_NVML_DEVICEGETTEMPERATUREV` | 33 | N, no contract/test |
| `nv_nvmlDeviceGetTemperature` | 35 | N, no contract/test |
| `nv_device`, `nv_device_count`, `nv_inited`, `nv_ret` | 51-54 | N, no contracts/test |
| `nv_cleanup` | 56 | N, no contract/test |
| `nv_init` | 64 | N, no contract/test |
| `nv_temp_gpu_get_max` | 84 | N, no contract/test |

### `macros.h` / config tables
`DBG` (8), `MAX` (13), `MIN` (14), `LEN` (15), `S_LITERAL` (16), `S_LEN` (17),
`DIE` (25), `DIE_GRACEFUL` (34), `likely`/`unlikely` (52-59), `ATTR_INLINE`
(87), `fn_temp`/`fn_temp_init` (`table-temp.h:26,33`) have no contracts. They
are exercised indirectly by the direct tests below; add `@brief` comment
blocks (comment only).

## 2. Gap analysis and concrete test design

Common harness: build the test binary from a generated overlay under
`/tmp/opencode/cfan-test-overlay` containing verbatim copies of the production
sources/headers, with **test-only** substitutions: `NVML_HEADER` → `fake_nvml.h`,
`CFAN_PATH` → `/tmp/opencode/cfan-test-runtime`, `CFAN_PRINT_TEMP_CPU` → 1
(to exercise the optional temp-write path), and the two commented NVML table
entries enabled (to exercise NVML callbacks). `main` in both programs is
renamed by macro to `cfan_main` / `cfan_print_main`, so tests call the real
`main` bodies directly. Link with `-Wl,--wrap=access,--wrap=glob,--wrap=signal,
--wrap=open,--wrap=read,--wrap=pread,--wrap=write,--wrap=pwrite,--wrap=nanosleep,
--wrap=calloc` for fault injection; wrappers default to the real function and
are armed only for the named case. No production source is modified by this.

All filesystem fixtures live under `/tmp/opencode` (temp files, fake sysfs
tree with a literal `/sys/` segment, PWM files, runtime dir). Fatal paths run
in `fork()` children and assert `SIGABRT`/nonzero exit plus file side effects.

### util.h / step.h / temp.h strengthening
- `c_read_line`, `c_read_line_at`: **positive** existing; **negative** cap 0 → -1;
  **edge** one-byte cap yields empty string, fd offset advanced by read but
  unchanged by `pread`; **fault** injected `EINTR` once → retry and full content.
- `c_write_full`, `c_pwrite_full`: **positive** existing; **negative** bad fd,
  wrapper returns 0 once → -1 (no infinite loop); **edge** len 0 → 0, fd offset
  unchanged for `pwrite`; **fault** injected `EINTR` once → full write.
- `c_atou_le3` / `c_utoa_le3_p`: existing positive + boundary cases retained.
- `c_step_get`: **edge** equal speed with `hot_secs=5` returns 0 (hot counter
  reset) and does not lower speed; **positive/negative** existing spike/ramp
  cases retained.

### `path.h`
- `u_stpcpy_len`: **positive** copies n bytes, returns `dst+n`, writes NUL at
  that position; **edge** n=0 writes NUL, source NUL mid-buffer is still copied
  verbatim for the remaining bytes. Update `@post` to match real behavior.
- `path_sysfs_resolve`: **positive** existing file returns original pointer;
  **negative** non-`/sys/` path and wrapped `GLOB_NOMATCH` → NULL; **edge**
  wrapped `glob()` success returns malloc'd first match; **fault** wrapped
  `glob()` error → NULL.

### `cfan.c`
- Replace `test_temp_max_skip_failure` with direct `c_temp_sysfs_max_get()`:
  **positive** two valid fake fds → max; **negative** all `-1` → sentinel and
  `global_temp_cpu_max` unchanged; **edge** one failed + one valid → valid max.
- `c_temp_max_get`: direct with `c_temp_fds` injected; **positive** sysfs+NVML
  fake temps → max; **negative** all sources `-1` → sentinel; **edge** one
  source failing.
- `c_gets_len`: **positive** temp file → bytes/NUL/len; **negative** missing
  path and empty file → -1; **edge** cap smaller than line → truncated line.
- `c_fanspeed_get`: **positive** "123\n" → 123; **negative** missing file → -1;
  **edge** 4-digit/truncated content → -1 or parsed per `c_atou_le3` contract.
- `c_fanspeed_max_get`: **positive** two fan files → max; **negative** bad path
  in child → `SIGABRT`; **edge** equal speeds.
- `c_puts_len`: **positive** O_CREAT|O_TRUNC write with mode 0644 verified;
  **negative** nonexistent directory → -1, `/dev/full` short write → -1;
  **edge** len 0 creates empty file.
- `c_putchar`: **positive** byte '2' written; **negative** bad path → -1.
- `c_speeds_set`: **positive** all fan fds get `"123\n"`; **edge** speed 0/255
  formatting; **negative** invalid fd in child → abort; verify fd offsets
  remain 0 (`pwrite`, no seek).
- `c_mode_setup`: **positive** test runtime dir, lock + curve file `"medium\n"`
  / `"high\n"`; **negative** pre-existing lock → second instance exits
  (`fork` child, `exit(EXIT_FAILURE)`); **edge** default curve creates no curve
  file but chmod path must still succeed.
- `c_mode_cleanup`: **positive** removes curve/lock/dir; **edge** called twice
  is harmless (errors ignored).
- Replace four `test_fd_guard_*` with direct `c_cleanup()`: **positive** all
  valid fds → safe speed written then auto restored, fds closed, runtime files
  removed; **negative** any `-1` fd → speed file untouched, auto still restored;
  **edge** mixed fd array and empty fan-enable table.
- `c_exit`: child calls `c_exit(EXIT_FAILURE)` → `SIGABRT` and PWM_ENABLE_AUTO
  present in fake enable file.
- `c_sig_handler`: direct call sets flag; repeated call idempotent.
- `c_sig_setup`: direct install, verify `sigaction` handler for
  SIGTERM/SIGINT/SIGHUP; **negative** wrapped `signal()` → `SIG_ERR` in child
  → abort; restore dispositions.
- `c_paths_sysfs_resolve`: direct with fake paths containing `/sys/`; wrapped
  `access()` forces resolution path and wrapped `glob()` returns a fake match;
  **negative** `glob()` error → child abort; **edge** unchanged path retained.
- `c_fans_enable`: **positive** fake enable files become '1'; **negative** bad
  path → child abort; **edge** one of several files failing still aborts.
- Replace `test_retry_loop_multiple_attempts` with direct `c_init()`: wrapped
  `open()` fails twice for a temp file then succeeds → exactly 3 attempts,
  nanosleep wrapper avoids delay; **negative** permanent failure → 10 attempts
  and child abort; **edge** all temp/fan fds non-`-1`, enable files '1'.
- `c_speed_get`: **positive** curve value at temp 55; **edge** curve endpoints
  0/119, curve pointer swapped to test-local table.
- `c_temp_write`: **positive** `"55000\n"` and length tracking; **edge**
  99→100 triggers truncation (removes trailing junk), same length does not
  truncate; **negative** read-only fd → child abort.
- `c_temp_cpu_init`: **positive** file created 0644 in test runtime dir;
  **negative** missing dir → child abort.
- `c_mainloop`: **positive** one iteration via nanosleep wrapper setting
  `c_sig_caught`, verifying curve→PWM write and temp_cpu file; **edge** equal
  speed with nonzero `hot_secs` → no redundant PWM write; **negative** invalid
  ramp config (`STEPDOWN_MAX > curve[0]`) → child abort.
- `c_inits`: direct call opens fake temp/fan fds and initializes fake NVML
  (test table variant), order recorded by fake NVML init counter.
- `main` (cfan): child with `--help` (stdout usage, exit 0), invalid option
  (stderr usage, exit 1), `--medium`/`--high` with `c_sig_caught=1` (curve file
  content, stdout message, clean shutdown).

### `cfan-print.c`
- `print_table`: capture stdout via `dup2`; **positive** test curve contains
  `x0%` / `x100%` markers and axis labels; **edge** all-zero table still prints
  every row; **negative** none (pure function).
- `find_curve`: **positive** curve file `"medium"`/`"high"` → expected table
  pointer, unknown text → default; **negative** missing file → child abort.
- `main` (cfan-print): child with curve file, captured stdout non-empty and
  exit 0.

### `curve.c`
- `curve_interpolate`: **positive** `points_med` endpoints (45 → TO_PWM(20),
  82 → TO_PWM(100)); **edge** interpolation at 60/70, empty points → all zero,
  single point → constant, duplicate x avoids division by zero; **negative**
  clamp out-of-range speeds to 0/255.
- `TO_PWM` / `points_med`: direct value assertions (200 → 51, 255 → 64;
  `points_med[0][0] == 45`, terminator NULL).

### `gpu-nvidia.h` (fake NVML shim in overlay)
- Fake shim records `nvmlInit`, `nvmlShutdown`, handle/count calls and returns
  configurable statuses/temperatures; no GPU or CUDA runtime needed.
- `nv_nvmlDeviceGetTemperature`: **positive** temperature propagated through
  `nvmlTemperature_v1`; **edge** alternative branch (`USE_NVML_DEVICEGETTEMPERATUREV=0`)
  in a second overlay variant; **negative** error status propagated.
- `nv_init`: **positive** fake count=2, handles allocated, `nv_inited=1`;
  **negative** init/count/handle/calloc failures → child abort (verify
  `nvmlShutdown` only when `nv_inited`).
- `nv_cleanup`: **positive** shutdown called once when initialized, `nv_device`
  freed; **edge** not initialized → no shutdown.
- `nv_temp_gpu_get_max`: **positive** fake temps {45,72} → 72; **edge** zero
  devices → 0; **negative** fake error → child abort.
- `NV_DIE_GRACEFUL`: **positive/negative** success does not exit; error prints
  and calls cleanup+abort in child.
- `NVML_HEADER`, `USE_NVML_DEVICEGETTEMPERATUREV`, `nv_*` globals: value/state
  assertions and contracts.

## 3. Integration harness

One test creates a fake sysfs tree under `/tmp/opencode/cfan-fixture/sys/devices/...`,
points `c_table_temps[0]` at a writable temp file (55000 mK) and fan PWM files
at temp files, calls `c_init()` → `c_temp_max_get()` → `c_speed_get()` →
`c_speeds_set()` → `c_cleanup()`, and asserts the final PWM content is the
curve value for 55°C and the enable files are restored to `'2'`.

Signal/lock-file integration: create the test runtime dir, call `c_mode_setup()`
once, fork a child that calls `c_mode_setup()` again and assert failure with
`"another instance"` on stderr; in the parent send SIGTERM to a child running
`c_sig_setup()` + `c_sig_handler` path and assert `c_sig_caught`, then call
`c_cleanup()` and assert PWM_ENABLE_AUTO restore and lock removal.

## 4. Documentation corrections

- `path.h:48`: change `@post` to "dst contains copied bytes and a NUL at the
  returned end" (implementation always writes `*dst = '\0'`), then test that.
- `cfan.c:137`: align `c_gets_len` note with `c_read_line`'s NUL behavior.
- `AGENTS.md:51`: 17 → actual count (42 before, update to new total after).
- `CHANGES.md:26`: 38/38 → 42/42 (and append a new dated entry for this phase).
- Add contracts to `curve.c`, `gpu-nvidia.h`, macros/types/globals listed above.

## 5. Verification

`make check`, `make`, and a `-fanalyzer` build (already in `CFLAGS`); all must
pass with no new in-scope warnings. Report before/after direct-function counts,
changed files, commands, and remaining gaps.

## 6. Execution summary (2026-11-27)

All planned direct tests, NVML variant tests, and both integration scenarios
were implemented and registered.

- Direct-function coverage: 8/40 → 40/40 functions called directly by case code
  (`usage` is a string global, not a function; the four pre-existing surrogate
  cases were retained but are no longer the only coverage for their targets).
- Registered cases: 42 → 135.
- `make check`: 135/135 passed.
- `make check-legacy-nvml`: 135/135 passed with the overlay flipping
  `USE_NVML_DEVICEGETTEMPERATUREV` to 0.
- `make`: exit 0; four warnings, all the pre-existing unused-function notices
  for `c_temp_write`, `c_temp_cpu_init`, `nv_init`, and `nv_temp_gpu_get_max`.
- `-fanalyzer` emitted no errors or new in-scope warnings; one existing-style
  path-note is reported for `test_path_sysfs_resolve_glob_error`.

Deviations from the plan, all verified against implementation:

- `USE_NVML_DEVICEGETTEMPERATUREV` is an object-like 0/1 flag, not a
  function-like macro; its contract and test were adjusted accordingly.
- `nv_nvmlDeviceGetTemperature()` reports NVML errors to its caller; the fatal
  path lives in `nv_temp_gpu_get_max()`, so the direct failure test asserts the
  returned status instead of expecting an abort.
- The sysfs fixture resolves to 72°C (not the 55°C source path), so the
  integration expects full high-curve PWM and a `72000` CPU temp output.
- `c_mode_setup()` uses `O_EXCL` for the curve file, so the signal integration
  lets it create the file instead of pre-writing it.

Remaining gaps: the test harness uses fake NVML state rather than a real CUDA
installation; the four unused-function warnings in the production build remain
outside this test-only phase.
