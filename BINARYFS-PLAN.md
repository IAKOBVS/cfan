# binaryfs Migration Plan (`binaryfs.h` across `nvspeed`, `cfan`, `dwmblocks-fast`)

Replace the fake-sysfs millidegree text IPC files (`/tmp/nvspeed/temp` and `/tmp/cfan/temp_cpu`) with `../binaryfs/binaryfs.h` shared-memory atomic `int64_t` counters storing whole degrees Celsius (°C). Real kernel sysfs/procfs/powercap sensors remain on fd-based `pread` paths.

**Design rules:**
1. Fix `binaryfs.h` portability, macro-collision, and stale-file issues first.
2. **All readers (`cfan` and `dwmblocks-fast`) use `bfs_read_weak` exclusively** — never `bfs_read_strong`, which loops forever on `EINTR` or hard errors (`EACCES`, `EPROTO`, `ELOOP`).

---

## 1. Fixes in `../binaryfs/binaryfs.h`

1. **Remove the `_GNU_SOURCE` / header-order hazard (`mkostemp`)**
   - Currently `binaryfs.h` defines `_GNU_SOURCE` internally and requires inclusion before any system header; including it after `macros.h` (which includes `<stdio.h>` and `<errno.h>`) or `<stdlib.h>`/`<unistd.h>` fails compilation on `mkostemp(tmp, O_CLOEXEC)` unless `-D_GNU_SOURCE` is passed on the compiler command line.
   - Replace `mkostemp(tmp, O_CLOEXEC)` in `bfs_internal_create_file` with POSIX `mkstemp(tmp)` followed by `fcntl(fd, F_SETFD, FD_CLOEXEC)` (checking `fcntl` errors), and remove the `#ifndef _GNU_SOURCE` / include-first constraint. (`open(... | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK)`, `CLOCK_MONOTONIC_COARSE`, and `flock` already compile cleanly after `macros.h` without `-D_GNU_SOURCE` under `-Wpedantic -Wall -Wextra`.)

2. **Avoid `likely`/`unlikely` macro collisions with `macros.h`**
   - `cfan/macros.h`, `nvspeed/macros.h`, and `dwmblocks-fast/macros.h` define `likely(x)` and `unlikely(x)` unconditionally (without `#ifndef`), and on non-glibc/Clang targets their `__builtin_expect((x), 1)` differs from `binaryfs.h`'s `__builtin_expect(!!(x), 1)`.
   - Either rename `binaryfs.h`'s internal hints to `BFS_LIKELY`/`BFS_UNLIKELY` (and `#undef` nothing) or only use them internally under private names so inclusion order relative to `macros.h` never triggers `-Wmacro-redefined`.

3. **Handle stale / legacy `-EPROTO` files in `bfs_write`**
   - `bfs_write` currently calls `bfs_internal_create_file` only when `bfs_internal_attach` returns `-ENOENT`. If a legacy text file (e.g., 6-byte `"45000\n"`) or a truncated/corrupt file already exists at `path`, `bfs_internal_attach` returns `-EPROTO` indefinitely and `bfs_write` never recovers.
   - Decide between (or combine):
     - Moving to fresh paths (e.g., `/dev/shm/nvspeed-temp` and `/dev/shm/cfan-temp-cpu`) plus one-time `unlink` of old `/tmp/...` text files.
     - Having `bfs_write` unlink and recreate the target when `bfs_internal_attach` returns `-EPROTO` (only if `lstat` confirms it is a regular file, not a symlink/directory).

4. **Add NULL handle guards in `bfs_read_weak` / `bfs_write`**
   - Match `bfs_reader_open`, `bfs_writer_open`, `bfs_reader_close`, and `bfs_writer_close` by checking `if (unlikely(!r || !value)) { errno = EINVAL; return false; }` in `bfs_read_weak` and `if (unlikely(!w)) return -EINVAL;` in `bfs_write`.

5. **Document `bfs_read_strong` limits & writer-exit semantics**
   - Document that `bfs_read_strong` has no timeout, signal check, or error exit (unsuitable for signal-driven daemons and statusbars).
   - Note that `bfs_internal_shm` has no writer-liveness heartbeat and `bfs_writer_close` leaves the file in place; writers should `unlink` their counter file on clean exit so `bfs_internal_revalidate` (`lstat` every ~1–2s via `CLOCK_MONOTONIC_COARSE`) detects `ENOENT` and detaches readers rather than serving stale values. (A writer crash via `SIGKILL` still leaves the last value in tmpfs until restart.)

---

## 2. `nvspeed` (GPU Temperature Writer)

Target files: `nvspeed/nvspeed.c`, `nvspeed/config.h`, `nvspeed/config.def.h`, `nvspeed/build.py`, `nvspeed/CHANGES.md`, `nvspeed/tests/`.

1. **Header & path configuration**
   - Fix the uncommitted `#include "bfs.h"` in `nvspeed/nvspeed.c` to include `binaryfs.h`.
   - Choose the counter path:
     - Keep `NVSPEED_PATH "/" NVSPEED_FILE_TEMP` (`/tmp/nvspeed/temp`), in which case `nv_mode_setup` must continue creating `NVSPEED_PATH` via `mkdir` (tightening `0777` to `0755` is recommended), **or**
     - Use `/dev/shm/nvspeed-temp` (as outlined in `nvspeed/MMAP.md`) so no parent `mkdir` is needed for the temp counter, while keeping a temporary `unlink("/tmp/nvspeed/temp")` in `nv_mode_cleanup` for upgrade cleanup.

2. **Replace text fd writer with `bfs_writer_ty`**
   - Under `#if NVSPEED_PRINT_TEMP`:
     - Replace `global_fd_temp`, `global_temp_old_sz`, `nv_temp_init()`, and `nv_temp_write()` with `static bfs_writer_ty global_bfs_temp;`.
     - Open the handle once via `bfs_writer_open(&global_bfs_temp, ...)` before entering the loop (`DIE_GRACEFUL(nv_ret)` on non-zero return).
     - In `nv_mainloop()`, initialize `last_max = (unsigned int)-1` (fixes the existing bug where `last_max = 0` skips writing an initial `0`°C reading) and write `(int64_t)max` via `bfs_write(&global_bfs_temp, (int64_t)max)`. Check the return value (handle `-EBUSY` vs hard failures via `DIE_GRACEFUL`).
     - In `nv_cleanup()`, call `bfs_writer_close(&global_bfs_temp)` before `nv_mode_cleanup()`. Keep `unlink` in `nv_mode_cleanup()` so clean daemon shutdowns detach readers.

3. **Contracts, tests, & changelog**
   - Update `@anchor spec_...` Doxygen contracts for modified/new symbols so `python3 build.py spec-check` passes.
   - Update `nvspeed` unit/integration tests to verify `bfs_writer_ty` output via `bfs_reader_ty` + `bfs_read_weak` in °C (removing obsolete `ftruncate`/`"000\n"` text assertions while keeping the `NVSPEED_PRINT_TEMP 0` build variant covered).
   - Document all changes in `nvspeed/CHANGES.md`.

---

## 3. `cfan` (GPU Temperature Reader + Optional CPU Temperature Writer)

Target files: `cfan/cfan.c`, `cfan/table-temp.h`, `cfan/table-temp.def.h`, `cfan/config.h`, `cfan/config.def.h`, `cfan/tooling/config.py`, `cfan/TEST-PLAN.md`, `cfan/CHANGES.md`, `cfan/tests/`.

1. **GPU temperature reader (replaces `"/tmp/nvspeed/temp"` in `c_table_temps[]`)**
   - Remove `"/tmp/nvspeed/temp"` from `c_table_temps[]` in `table-temp.h` (`c_table_temps[]` / `c_temp_fds[]` / `c_temp_fd_get` remain strictly for real sysfs millidegree files).
   - Add a `bfs_reader_ty` handle (`c_gpu_bfs_reader`) with init, read, and cleanup helpers wired through `c_table_fn_init[]` and `c_table_fn_temps[]` (gated by a config macro such as `CFAN_USE_GPU_BFS` and path macro `CFAN_GPU_BFS_PATH`):
     - Init: `bfs_reader_open(&c_gpu_bfs_reader, CFAN_GPU_BFS_PATH)`.
     - Read (`c_temp_gpu_bfs_get(void)`): call `bfs_read_weak(&c_gpu_bfs_reader, &val)`.
       - If `bfs_read_weak` returns `false`, return `(unsigned int)-1` immediately (never `bfs_read_strong`, so `cfan` continues processing `c_sig_caught` and CPU temps if `nvspeed` is absent or stopped).
       - Validate bounds before returning: `if (unlikely(val < 0 || val >= (int64_t)LEN(c_table_temptospeed_med))) return (unsigned int)-1;` so `c_speed_get()` never indexes `temptospeed[temp]` out of bounds.
     - Cleanup (`c_cleanup`): call `bfs_reader_close(&c_gpu_bfs_reader)`.

2. **CPU temperature writer (`#if CFAN_PRINT_TEMP_CPU`)**
   - Replace `global_fd_temp_cpu`, `global_temp_cpu_old_sz`, `c_temp_cpu_init()`, and `c_temp_write()` with `static bfs_writer_ty global_bfs_temp_cpu;`:
     - Call `bfs_writer_open` at startup, `bfs_write(&global_bfs_temp_cpu, (int64_t)max_cpu)` in `c_mainloop` (initializing `last_max_cpu = (unsigned int)-1` instead of `0`), and `bfs_writer_close` in `c_cleanup()`.
     - Update `c_mode_cleanup()` to `unlink` the `CFAN_FILE_TEMP_CPU` path on clean exit (fixing the pre-existing `rmdir(CFAN_PATH)` `ENOTEMPTY` failure when `CFAN_PRINT_TEMP_CPU` is enabled).

3. **Build, test harness, & documentation**
   - Add `binaryfs.h` to header dependency tracking (`tooling/config.py` `BASE_REQUIRED_HEADERS` / `TEST_SOURCES` and `Makefile.legacy` `REQ`) if copied/vendored or referenced via include path.
   - Account for `cfan`'s link-time syscall wrappers (`-Wl,--wrap=open`, `-Wl,--wrap=write`, `-Wl,--wrap=nanosleep` in `tooling/config.py`) when testing `cfan.c` paths that call `bfs_write` / `bfs_read_weak` (`open` in `bfs_internal_attach` and `write` in `bfs_internal_create_file` hit the wrappers).
   - Update `@anchor spec_...` contracts, `TEST-PLAN.md`, and `CHANGES.md` (with date, time, and description), then verify `make check` and `make check-legacy-nvml` (and `spec-check`).

---

## 4. `dwmblocks-fast` (GPU Temperature Reader + Future `USE_CFAN` Helper)

Target files: `dwmblocks-fast/blocks/gpu-nvidia.c`, `dwmblocks-fast/blocks/temp.c`, `dwmblocks-fast/blocks/temp.h`, `dwmblocks-fast/blocks.h`, `dwmblocks-fast/blocks.def.h`, `dwmblocks-fast/config.h`, `dwmblocks-fast/build.py`.

1. **GPU temperature block (`USE_NVSPEED` in `blocks/gpu-nvidia.c`)**
   - Replace `b_gpu_temp_fd` and the `open` + `b_write_tempfd` path in `b_write_gpu_temp()` with a `bfs_reader_ty` (`b_gpu_temp_bfs`) using `bfs_read_weak` (never `bfs_read_strong`, preserving the non-blocking contract in `blocks/cpu.c`):
     - Lazily call `bfs_reader_open(&b_gpu_temp_bfs, temp_file)` once (when uninitialized; note `temp_file` comes from `g_blocks[].arg`, e.g., `"/tmp/nvspeed/temp"` or `"/dev/shm/nvspeed-temp"`).
     - Call `bfs_read_weak(&b_gpu_temp_bfs, &val)`:
       - On `false`: return `u_stpcpy_len(dst, S_LITERAL("?"))` immediately; the next periodic tick retries and automatically recovers across `nvspeed` restarts via `bfs_internal_revalidate` (fixing the stuck unlinked-fd issue in `b_gpu_temp_fd`).
       - On `true`: format whole degrees °C directly instead of `b_temp_format` (`"000\n"` stripping). Guard against `val < 0 || val > 999` (return `"?"` or format via `u_utoa_p` for `> 999`) because `u_utoa_le3_p()` asserts `num <= 999` in debug builds.
   - `g_handler_term` (`_Exit` on `SIGTERM`/`SIGINT`) bypasses `g_status_cleanup`, which is safe for `bfs_reader_ty` (no locks held; kernel unmaps on exit). `SIGHUP` restarts (`g_handler_restart` → `b_init`) also remain safe.

2. **CPU temperature block (`blocks/cpu.c`) & shared helper**
   - `b_write_cpu_temp()` currently reads real kernel sysfs (`TEMP_FILE_CPU`) and `USE_CFAN` is `0` and unreferenced in `blocks/`. Keep `b_write_tempfd()` for kernel sysfs paths.
   - Put the `bfs_read_weak` + bounds-check + formatting logic into a shared helper (e.g., `b_write_bfs_temp` in `blocks/temp.c` / `blocks/temp.h`) so `b_write_gpu_temp` (`USE_NVSPEED`) and any future `USE_CFAN` branch in `b_write_cpu_temp` share one code path without duplication.

3. **Build, `spec-check`, & tests**
   - Update `build.py` (`HEADERS` / `REQ_SOURCES` / test headers) and `@anchor spec_...` docblocks, update tests covering `b_write_gpu_temp`, and verify the build, unit tests, and `spec-check`.

---

## 5. Rollout & Verification Order

1. **Apply Phase 1 (`binaryfs.h`)** and compile-test inclusion both before and after `macros.h` under `-Wpedantic -pedantic -Wall -Wextra -Wshadow -fanalyzer`.
2. **Apply Phase 2 (`nvspeed`)**, remove any leftover legacy `/tmp/nvspeed/temp` text file, and run `nvspeed` tests + `spec-check`.
3. **Apply Phase 3 (`cfan`)** and Phase 4 (`dwmblocks-fast`), remove any leftover `/tmp/cfan/temp_cpu` text file, and run each project's test suite + `spec-check`.
4. **End-to-end smoke test** across all three binaries:
   - Start `cfan` and `dwmblocks-fast` *before* `nvspeed`: verify `cfan` does not hang, handles `SIGTERM`, and continues CPU fan control while `dwmblocks-fast` renders `?`.
   - Start `nvspeed`: verify both readers pick up live GPU temperatures within ~1–2s.
   - Restart `nvspeed` (`./reload`): verify both readers re-attach automatically without needing restart.
   - Stop `nvspeed` cleanly: verify `unlink` causes both readers to detach within ~1–2s (`?` in `dwmblocks-fast`, `-1`/fallback in `cfan`) rather than reading stale temps.
