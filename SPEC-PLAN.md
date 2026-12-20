# SPEC-PLAN — cfan

## Scope

Planning only. No source comments or tests were modified before this plan was completed for all five projects.

## 1. Inventory

| # | Thing | Kind | File:Line | Current contract |
|---|---|---|---:|---|
| 1 | `c_temp_sysfs_max_get` | function | `cfan.c:41-60` | None |
| 2 | `c_temp_max_get` | static function | `cfan.c:63-80` | None |
| 3 | `c_gets_len` | static function | `cfan.c:83-97` | None |
| 4 | `c_fanspeed_get` | static function | `cfan.c:100-107` | None |
| 5 | `c_fanspeed_max_get` | static function | `cfan.c:110-123` | None |
| 6 | `c_puts_len` | static function | `cfan.c:126-138` | None |
| 7 | `c_putchar` | static function | `cfan.c:141-144` | None |
| 8 | `c_speeds_set` | static function | `cfan.c:153-171` | None |
| 9 | `c_mode_setup` | static function | `cfan.c:174-197` | None |
| 10 | `c_mode_cleanup` | static function | `cfan.c:200-205` | None |
| 11 | `c_cleanup` | static function | `cfan.c:208-229` | None |
| 12 | `c_exit` | function | `cfan.c:232-236` | None |
| 13 | `c_sig_handler` | static function | `cfan.c:239-243` | None |
| 14 | `c_sig_setup` | static function | `cfan.c:246-254` | None |
| 15 | `c_paths_sysfs_resolve` | static function | `cfan.c:257-287` | None |
| 16 | `c_fans_enable` | static function | `cfan.c:290-295` | None |
| 17 | `c_init` | function | `cfan.c:298-319` | None |
| 18 | `c_speed_get` | static function | `cfan.c:322-328` | None |
| 19 | `c_temp_write` | static function | `cfan.c:331-350` | None |
| 20 | `c_temp_cpu_init` | static function | `cfan.c:353-365` | None |
| 21 | `c_mainloop` | static function | `cfan.c:368-408` | None |
| 22 | `c_inits` | static function | `cfan.c:411-415` | None |
| 23 | `main` | function | `cfan.c:431-455` | None |
| 24 | `print_table` | function | `cfan-print.c:14-63` | None |
| 25 | `find_curve` | function | `cfan-print.c:66-81` | None |
| 26 | `main` | function | `cfan-print.c:84-88` | None |
| 27 | `c_step_get` | static function | `step.h:11-30` | None |
| 28 | `c_temp_fd_get` | static function | `temp.h:9-22` | None |
| 29 | `c_read_line` | static function | `util.h:14-39` | None |
| 30 | `c_read_line_at` | static function | `util.h:42-67` | None |
| 31 | `c_write_full` | static function | `util.h:70-89` | None |
| 32 | `c_pwrite_full` | static function | `util.h:92-111` | None |
| 33 | `c_atou_le3` | static function | `util.h:114-125` | None |
| 34 | `c_utoa_le3_p` | static function | `util.h:128-143` | None |
| 35 | `u_stpcpy_len` | static function | `path.h:38-52` | None |
| 36 | `path_sysfs_resolve` | static function | `path.h:55-112` | None |

## 2. Analysis against required tags

All 36 inventoried functions currently lack Doxygen contracts. Each needs `@brief`, description, `@pre`, `@param` per real parameter (none for void/empty), `@return` for non-void, `@post`, `@par Side Effects:`, `@par Threading and Reentrancy:`, `@note`, and unique `@anchor spec_<name>`. 

Test gaps: cfan has `test.c` covering `c_atou_le3`, `c_utoa_le3_p`, `c_temp_fd_get`, `c_step_get` but tests are not organized under a spec-mapped harness with positive/negative/boundary naming; many functions (sysfs IO, fan control, init/cleanup, path resolution, print/find_curve, main CLI) lack unit coverage. NVSPEED_PRINT_TEMP_CPU/CFAN_PRINT_TEMP_CPU branches and error paths need tests with mocks/tempfiles.

## 3. Drafted Doxygen specs

### 1) `c_temp_sysfs_max_get` (`cfan.c:41`)
```c
/**
 * @brief c_temp_sysfs_max_get: read all configured sysfs temperature sensors and return the maximum.
 *
 * Iterates c_temp_fds/c_table_temps, reads each temperature via c_temp_fd_get,
 * tracks the maximum valid reading, and updates global_temp_cpu_max for the
 * configured CPU sensor index when CFAN_PRINT_TEMP_CPU is enabled.
 *
 * @pre c_temp_fds has been initialized by c_init; c_table_temps entries correspond to c_temp_fds.
 *
 * @return unsigned int Maximum valid temperature in degrees C, or (unsigned int)-1 if no sensor could be read.
 * @post On success, returns max of valid readings; failed sensors are skipped with debug logging.
 * @par Side Effects:
 *   Reads from sysfs file descriptors; may write debug output to stderr; may update global_temp_cpu_max.
 * @par Threading and Reentrancy:
 *   Not thread-safe; reads/writes process-global state and shared fds.
 *
 * @note A single failed sensor does not abort the scan; all-failure returns -1.
 * @anchor spec_c_temp_sysfs_max_get
 */
```

### 2) `c_temp_max_get` (`cfan.c:63`)
```c
/**
 * @brief c_temp_max_get: compute maximum temperature across all configured temperature sources.
 *
 * Calls each function in c_table_fn_temps, ignoring failures ((unsigned int)-1),
 * and returns the highest valid temperature.
 *
 * @pre c_table_fn_temps contains valid function pointers; dependent subsystems initialized as needed.
 *
 * @return unsigned int Maximum valid temperature in degrees C, or (unsigned int)-1 when no source is valid.
 * @post Returns max valid source value; no state mutation except debug logging.
 * @par Side Effects:
 *   Invokes temperature source callbacks; may write debug output to stderr.
 * @par Threading and Reentrancy:
 *   Depends on callback thread safety; this function itself has no local static state.
 *
 * @note Used by c_mainloop to select fan speed from the active curve.
 * @anchor spec_c_temp_max_get
 */
```

### 3) `c_gets_len` (`cfan.c:83`)
```c
/**
 * @brief c_gets_len: read a single line from a file path into a caller buffer.
 *
 * Opens filename read-only, reads one line via c_read_line, closes the file,
 * and stores bytes read in *dst_len.
 *
 * @pre filename is a valid path; dst is writable for *dst_len bytes; dst_len is non-NULL.
 * @param const char *filename Path to read.
 * @param char *dst Destination buffer for line bytes.
 * @param unsigned int *dst_len In: buffer capacity; out: bytes read on success.
 *
 * @return int 0 on success, -1 on open/read/empty/close failure.
 * @post On success, dst contains read bytes and *dst_len is updated; on failure, contents are unspecified.
 * @par Side Effects:
 *   Performs open/read/close syscalls; sets errno on syscall failures.
 * @par Threading and Reentrancy:
 *   Reentrant; no shared mutable state.
 *
 * @note The returned line is not NUL-terminated unless already present in file data.
 * @anchor spec_c_gets_len
 */
```

### 4) `c_fanspeed_get` (`cfan.c:100`)
```c
/**
 * @brief c_fanspeed_get: read and parse a fan speed value from a sysfs file.
 *
 * Reads a line from filename and converts it using c_atou_le3.
 *
 * @pre filename points to a readable fan speed sysfs attribute.
 * @param const char *filename Sysfs fan speed file path.
 *
 * @return unsigned int Parsed fan speed, or (unsigned int)-1 on read/parse failure.
 * @post No caller-visible state changed on success except return value.
 * @par Side Effects:
 *   Reads file contents from filesystem.
 * @par Threading and Reentrancy:
 *   Reentrant; no shared mutable state.
 *
 * @note Expects decimal value with up to three digits before newline.
 * @anchor spec_c_fanspeed_get
 */
```

### 5) `c_fanspeed_max_get` (`cfan.c:110`)
```c
/**
 * @brief c_fanspeed_max_get: determine the maximum current speed across configured fans.
 *
 * Reads each fan speed from c_table_fans and returns the maximum value.
 *
 * @pre c_table_fans contains valid readable sysfs paths.
 *
 * @return unsigned int Maximum fan speed in raw sysfs units.
 * @post Returns max observed speed; fatal read errors terminate via DIE_GRACEFUL.
 * @par Side Effects:
 *   Reads sysfs files, emits debug logs, may terminate process on read failure.
 * @par Threading and Reentrancy:
 *   Not thread-safe due to global error/cleanup behavior.
 *
 * @note Used at startup to initialize last_speed for ramping logic.
 * @anchor spec_c_fanspeed_max_get
 */
```

### 6) `c_puts_len` (`cfan.c:126`)
```c
/**
 * @brief c_puts_len: write a fixed-length buffer to a file path.
 *
 * Opens filename with O_WRONLY|oflag and mode, writes len bytes via c_write_full,
 * and closes the file descriptor.
 *
 * @pre filename is valid; buf points to len readable bytes; mode used when creating file.
 * @param const char *filename Target file path.
 * @param int oflag Additional open flags.
 * @param const char *buf Data to write.
 * @param unsigned int len Number of bytes to write.
 * @param mode_t mode File mode for creation.
 *
 * @return int 0 on success, -1 on open/write/close failure.
 * @post On success, all len bytes were written; on failure, file contents may be partial.
 * @par Side Effects:
 *   Performs filesystem open/write/close operations.
 * @par Threading and Reentrancy:
 *   Reentrant; no shared mutable state.
 *
 * @note Used for lock/curve/runtime metadata files.
 * @anchor spec_c_puts_len
 */
```

### 7) `c_putchar` (`cfan.c:141`)
```c
/**
 * @brief c_putchar: write a single byte to a file path.
 *
 * Thin wrapper over c_puts_len for one-byte writes.
 *
 * @pre filename is valid and writable according to oflag.
 * @param const char *filename Target file path.
 * @param int oflag Additional open flags.
 * @param char c Byte to write.
 *
 * @return int 0 on success, -1 on failure.
 * @post On success, byte c is written to filename.
 * @par Side Effects:
 *   Performs filesystem open/write/close operations.
 * @par Threading and Reentrancy:
 *   Reentrant; no shared mutable state.
 *
 * @note Used for PWM enable/control writes.
 * @anchor spec_c_putchar
 */
```

### 8) `c_speeds_set` (`cfan.c:153`)
```c
/**
 * @brief c_speeds_set: write a PWM speed to all configured fan file descriptors.
 *
 * Formats speed as decimal with newline and pwrite()s it at offset 0 to every fan fd.
 *
 * @pre c_fan_fds are open writable fds; speed is in expected 0-255 range.
 * @param unsigned int speed PWM speed value to apply.
 *
 * @return int 0 on success; fatal write errors terminate via DIE_GRACEFUL.
 * @post On success, all configured fans receive the speed value.
 * @par Side Effects:
 *   Writes to fan sysfs fds; debug logging; may terminate process on write failure.
 * @par Threading and Reentrancy:
 *   Not thread-safe; uses global fan fd table.
 *
 * @note Keeps file offsets unchanged by using pwrite.
 * @anchor spec_c_speeds_set
 */
```

### 9) `c_mode_setup` (`cfan.c:174`)
```c
/**
 * @brief c_mode_setup: create cfan runtime directory, lock, and curve metadata.
 *
 * Creates CFAN_PATH, creates exclusive lock file, writes selected curve name for
 * medium/high modes, and chmods curve file.
 *
 * @pre temptospeed points to a configured fan curve.
 *
 * @return void No value is returned on success.
 * @post On success, runtime files exist; on failure, process exits via c_exit/exit.
 * @par Side Effects:
 *   Filesystem mkdir/open/write/chmod; stderr output; process termination on errors.
 * @par Threading and Reentrancy:
 *   Not thread-safe; startup-only single-instance guard.
 *
 * @note Lock file prevents concurrent cfan instances.
 * @anchor spec_c_mode_setup
 */
```

### 10) `c_mode_cleanup` (`cfan.c:200`)
```c
/**
 * @brief c_mode_cleanup: remove cfan runtime curve and lock files.
 *
 * Best-effort unlinks curve/lock files and removes CFAN_PATH directory.
 *
 * @pre CFAN_PATH and file macros are valid strings.
 *
 * @return void No value is returned.
 * @post Runtime files removed when permitted; errors ignored.
 * @par Side Effects:
 *   Filesystem unlink/rmdir operations.
 * @par Threading and Reentrancy:
 *   Not synchronized with concurrent setup/cleanup.
 *
 * @note Used by c_cleanup during shutdown/error handling.
 * @anchor spec_c_mode_cleanup
 */
```

### 11) `c_cleanup` (`cfan.c:208`)
```c
/**
 * @brief c_cleanup: restore safe fan state and release cfan resources.
 *
 * Sets fans to default speed when fds are valid, restores auto PWM enable,
 * closes temp/fan fds, and removes runtime files.
 *
 * @pre Global fd arrays and table paths are initialized or sentinel-filled.
 *
 * @return void No value is returned.
 * @post Fans restored toward safe/auto state; fds closed; runtime files cleaned best-effort.
 * @par Side Effects:
 *   Writes sysfs controls, closes fds, filesystem cleanup, debug/error termination paths.
 * @par Threading and Reentrancy:
 *   Not thread-safe; mutates global fd arrays and process state.
 *
 * @note Safe default speed is applied before switching to AUTO to avoid fan spikes.
 * @anchor spec_c_cleanup
 */
```

### 12) `c_exit` (`cfan.c:232`)
```c
/**
 * @brief c_exit: clean up cfan state and terminate abnormally.
 *
 * Runs c_cleanup and then aborts the process.
 *
 * @pre status indicates failure context; global state may be partially initialized.
 * @param int status Exit/status context (unused by current implementation).
 *
 * @return void This function does not return.
 * @post Process terminates via abort().
 * @par Side Effects:
 *   Performs cleanup side effects and terminates process with abort.
 * @par Threading and Reentrancy:
 *   Not reentrant; cleanup touches global state.
 *
 * @note Uses abort() to signal abnormal termination.
 * @anchor spec_c_exit
 */
```

### 13) `c_sig_handler` (`cfan.c:239`)
```c
/**
 * @brief c_sig_handler: mark cfan for graceful shutdown on signal.
 *
 * Sets volatile sig_atomic_t c_sig_caught.
 *
 * @pre Installed as signal handler.
 * @param int signum Received signal number.
 *
 * @return void No value is returned.
 * @post c_sig_caught is set to 1.
 * @par Side Effects:
 *   Writes global c_sig_caught.
 * @par Threading and Reentrancy:
 *   Async-signal-safe by design; writes only sig_atomic_t.
 *
 * @note Main loop polls c_sig_caught.
 * @anchor spec_c_sig_handler
 */
```

### 14) `c_sig_setup` (`cfan.c:246`)
```c
/**
 * @brief c_sig_setup: install cfan signal handlers.
 *
 * Registers c_sig_handler for SIGTERM, SIGINT, and SIGHUP; dies on failure.
 *
 * @pre Called during startup before entering main loop.
 *
 * @return void No value is returned on success.
 * @post On success, shutdown signals set c_sig_caught.
 * @par Side Effects:
 *   Installs signal handlers; may terminate on error.
 * @par Threading and Reentrancy:
 *   Startup-only; not thread-safe.
 *
 * @note Uses DIE() on signal registration failure.
 * @anchor spec_c_sig_setup
 */
```

### 15) `c_paths_sysfs_resolve` (`cfan.c:257`)
```c
/**
 * @brief c_paths_sysfs_resolve: resolve hwmon/thermal wildcard sysfs paths to concrete paths.
 *
 * Iterates fan, fan-enable, and temp path tables; for paths containing /sys/,
 * resolves numeric suffixes via path_sysfs_resolve and replaces table entries.
 *
 * @pre Path tables contain mutable string pointers; path_sysfs_resolve available.
 *
 * @return void No value is returned on success.
 * @post Sysfs table entries point to resolved concrete paths where needed.
 * @par Side Effects:
 *   May allocate replacement path strings; debug logging; may DIE on resolution failure.
 * @par Threading and Reentrancy:
 *   Not thread-safe; mutates global path tables.
 *
 * @note Resolved malloc'd paths are retained for process lifetime.
 * @anchor spec_c_paths_sysfs_resolve
 */
```

### 16) `c_fans_enable` (`cfan.c:290`)
```c
/**
 * @brief c_fans_enable: set configured fans to manual PWM control mode.
 *
 * Writes PWM_ENABLE_MANUAL to each fan enable sysfs file.
 *
 * @pre c_table_fans_enable contains valid paths; permissions allow write.
 *
 * @return void No value is returned on success.
 * @post Fan enable files set to manual mode; on failure process exits via DIE_GRACEFUL.
 * @par Side Effects:
 *   Writes sysfs files; may terminate process.
 * @par Threading and Reentrancy:
 *   Not thread-safe with concurrent fan control.
 *
 * @note Manual mode is required before writing PWM speed values.
 * @anchor spec_c_fans_enable
 */
```

### 17) `c_init` (`cfan.c:298`)
```c
/**
 * @brief c_init: initialize cfan file descriptors and enable manual fan control.
 *
 * Resolves sysfs paths, opens temp and fan fds with retries for temps, and enables manual PWM mode.
 *
 * @pre Config tables populated; process has sysfs permissions.
 *
 * @return void No value is returned on success.
 * @post c_temp_fds/c_fan_fds opened, fans set to manual; fatal errors terminate via DIE_GRACEFUL.
 * @par Side Effects:
 *   Sysfs path resolution, open syscalls, sleeps on temp retry, sysfs writes.
 * @par Threading and Reentrancy:
 *   Not thread-safe; initializes global fd arrays.
 *
 * @note Temp fd open retries up to 10 attempts with nanosleep interval.
 * @anchor spec_c_init
 */
```

### 18) `c_speed_get` (`cfan.c:322`)
```c
/**
 * @brief c_speed_get: select target fan speed from the active curve for a temperature.
 *
 * Returns temptospeed[temp] as the next desired fan speed.
 *
 * @pre temp indexes within temptospeed table bounds.
 * @param unsigned int temp Current temperature in degrees C.
 *
 * @return unsigned int Target fan speed from active curve.
 * @post No state mutation except optional debug logging.
 * @par Side Effects:
 *   May emit debug log.
 * @par Threading and Reentrancy:
 *   Reentrant if temptospeed is stable; reads global curve pointer.
 *
 * @note Caller applies ramping through c_step_get.
 * @anchor spec_c_speed_get
 */
```

### 19) `c_temp_write` (`cfan.c:331`)
```c
/**
 * @brief c_temp_write: write CPU temperature to runtime file in millidegrees.
 *
 * Formats temp, appends "000\n", truncates file on size change, and pwrite()s at offset 0.
 *
 * @pre fd is writable; old_temp_len is non-NULL.
 * @param int fd Temperature file descriptor.
 * @param unsigned int temp Temperature in degrees C.
 * @param unsigned int *old_temp_len Previous written length, updated on success.
 *
 * @return int 0 on success; errors terminate via DIE_GRACEFUL and return -1.
 * @post On success, file contains "<temp>000\n".
 * @par Side Effects:
 *   ftruncate/pwrite filesystem operations; may terminate process.
 * @par Threading and Reentrancy:
 *   Not thread-safe for same fd/length state.
 *
 * @note Mirrors hwmon-style millidegree formatting.
 * @anchor spec_c_temp_write
 */
```

### 20) `c_temp_cpu_init` (`cfan.c:353`)
```c
/**
 * @brief c_temp_cpu_init: create and permission the CPU temperature output file.
 *
 * Opens/creates CFAN_PATH/CFAN_FILE_TEMP_CPU for writing and chmods it to 0644.
 *
 * @pre CFAN_PATH exists and is writable.
 *
 * @return int Open file descriptor on success; fatal errors terminate via DIE_GRACEFUL.
 * @post On success, CPU temp file exists with expected permissions.
 * @par Side Effects:
 *   File creation/open/chmod; stderr on chmod failure; may terminate.
 * @par Threading and Reentrancy:
 *   Startup-only; not synchronized.
 *
 * @note Used only when CFAN_PRINT_TEMP_CPU is enabled.
 * @anchor spec_c_temp_cpu_init
 */
```

### 21) `c_mainloop` (`cfan.c:368`)
```c
/**
 * @brief c_mainloop: run cfan temperature sampling and fan control loop.
 *
 * Initializes optional CPU temp output, validates ramp config, then repeatedly
 * reads max temp, computes and ramps speed, updates fans when needed, and sleeps.
 *
 * @pre c_init completed; active fan curve and fd tables valid.
 *
 * @return void No value is returned.
 * @post Returns when c_sig_caught becomes set.
 * @par Side Effects:
 *   Reads sysfs temps, writes fan speeds, optional temp file writes, sleeps, debug logging, may terminate.
 * @par Threading and Reentrancy:
 *   Not thread-safe; owns main control-loop global state.
 *
 * @note Ramping uses c_step_get with SPIKE_MAX/SPIKE_TEMP_MAX hysteresis behavior.
 * @anchor spec_c_mainloop
 */
```

### 22) `c_inits` (`cfan.c:411`)
```c
/**
 * @brief c_inits: invoke configured initialization callbacks.
 *
 * Calls each function in c_table_fn_init in order.
 *
 * @pre c_table_fn_init contains valid callable function pointers.
 *
 * @return void No value is returned.
 * @post All configured init callbacks have been invoked.
 * @par Side Effects:
 *   Executes callback side effects.
 * @par Threading and Reentrancy:
 *   Depends on callbacks; function itself has no static mutable state.
 *
 * @note Currently used for startup extension points (e.g., CUDA init hooks).
 * @anchor spec_c_inits
 */
```

### 23) `main` (`cfan.c:431`)
```c
/**
 * @brief main: parse cfan CLI, initialize subsystems, and run control loop.
 *
 * Handles --help/--medium/--high, sets up signals/runtime files/init hooks,
 * runs main loop, and cleans up.
 *
 * @pre argc/argv valid; system provides required sysfs/NVML dependencies as configured.
 * @param int argc Argument count.
 * @param char **argv Argument vector.
 *
 * @return int EXIT_SUCCESS on normal shutdown; exits on invalid args or fatal errors.
 * @post On normal return, cleanup has been performed.
 * @par Side Effects:
 *   CLI parsing output, signal setup, sysfs/NVML interaction, fan control, filesystem writes.
 * @par Threading and Reentrancy:
 *   Program entry point; not reentrant.
 *
 * @note Invalid options print usage to stderr and exit failure.
 * @anchor spec_main_cfan
 */
```

### 24) `print_table` (`cfan-print.c:14`)
```c
/**
 * @brief print_table: render a cfan curve table as ASCII to stdout.
 *
 * Prints temperature rows and a percentage axis for the provided curve.
 *
 * @pre table points to table_len readable entries.
 * @param const unsigned char *table Fan curve table indexed by temperature.
 *
 * @return void No value is returned.
 * @post Curve visualization written to stdout.
 * @par Side Effects:
 *   Writes formatted output to stdout.
 * @par Threading and Reentrancy:
 *   Reentrant aside from shared stdout.
 *
 * @note Uses 0-255 PWM values scaled to percentage for display.
 * @anchor spec_print_table_cfan_print
 */
```

### 25) `find_curve` (`cfan-print.c:66`)
```c
/**
 * @brief find_curve: read runtime curve selection and return corresponding table.
 *
 * Reads CFAN_PATH/CFAN_FILE_CURVE and maps "medium"/"high" to tables, defaulting otherwise.
 *
 * @pre Runtime curve file exists and is readable.
 *
 * @return const unsigned char * Pointer to selected static curve table.
 * @post Returns valid curve table pointer or aborts on read/close failure.
 * @par Side Effects:
 *   Reads filesystem; may assert/abort on failures.
 * @par Threading and Reentrancy:
 *   Reentrant aside from filesystem/global errno; returns static pointer.
 *
 * @note Uses c_read_line and closes the file descriptor before returning.
 * @anchor spec_find_curve_cfan_print
 */
```

### 26) `main` (`cfan-print.c:84`)
```c
/**
 * @brief main: print the currently active cfan curve.
 *
 * Resolves active curve with find_curve and prints it with print_table.
 *
 * @pre Runtime cfan curve file is available.
 *
 * @return int Returns 0 on success.
 * @post Curve table printed to stdout or process aborted on read failure.
 * @par Side Effects:
 *   File reads and stdout writes.
 * @par Threading and Reentrancy:
 *   Program entry point; not reentrant.
 *
 * @note Companion utility to running cfan daemon.
 * @anchor spec_main_cfan_print
 */
```

### 27) `c_step_get` (`step.h:11`)
```c
/**
 * @brief c_step_get: compute ramped fan speed and hot-seconds hysteresis state.
 *
 * Limits upward spikes during short hot intervals below SPIKE_TEMP_MAX and always
 * limits downward changes to STEPDOWN_MAX.
 *
 * @pre curr_speed is non-NULL; speed values are in 0-255 domain.
 * @param unsigned int *curr_speed In/out desired speed; adjusted to ramped speed.
 * @param unsigned int last_speed Previously applied speed.
 * @param unsigned int temp Current temperature in degrees C.
 * @param unsigned int hot_secs Current hot-seconds counter.
 *
 * @return unsigned int Updated hot-seconds counter.
 * @post *curr_speed contains ramp-limited speed; return value is 0 or hot_secs+1 on spike hold.
 * @par Side Effects:
 *   May write debug logs; mutates *curr_speed.
 * @par Threading and Reentrancy:
 *   Reentrant; no shared mutable state.
 *
 * @note Prevents rapid fan oscillation on short browser/load spikes.
 * @anchor spec_c_step_get
 */
```

### 28) `c_temp_fd_get` (`temp.h:9`)
```c
/**
 * @brief c_temp_fd_get: read a sysfs millidegree temperature from an open fd.
 *
 * Reads line at offset 0, strips trailing "000" millidegrees, NUL-terminates,
 * and parses with c_atou_le3.
 *
 * @pre fd refers to readable sysfs temp file containing millidegrees.
 * @param int fd Open file descriptor.
 *
 * @return unsigned int Temperature in degrees C, or (unsigned int)-1 on read/format failure.
 * @post File offset unchanged by pread semantics; returns parsed Celsius value.
 * @par Side Effects:
 *   Reads from file descriptor.
 * @par Threading and Reentrancy:
 *   Reentrant; no shared mutable state.
 *
 * @note Requires at least one digit before the trailing "000".
 * @anchor spec_c_temp_fd_get
 */
```

### 29) `c_read_line` (`util.h:14`)
```c
/**
 * @brief c_read_line: read bytes from fd until newline, EOF, or buffer capacity.
 *
 * Reads one byte at a time into buf, omits '\n' from output, and returns count.
 *
 * @pre buf has capacity cap > 0; fd is readable.
 * @param int fd File descriptor to read.
 * @param char *buf Destination buffer.
 * @param size_t cap Buffer capacity.
 *
 * @return ssize_t Number of bytes stored, 0 on EOF before data, -1 on read error.
 * @post On success, buf contains line bytes without trailing newline.
 * @par Side Effects:
 *   Reads from fd; advances file offset.
 * @par Threading and Reentrancy:
 *   Reentrant; no shared mutable state.
 *
 * @note Partial lines larger than cap return cap bytes read so far.
 * @anchor spec_c_read_line
 */
```

### 30) `c_read_line_at` (`util.h:42`)
```c
/**
 * @brief c_read_line_at: read a line from fd at a fixed offset using pread.
 *
 * Like c_read_line but uses pread and does not modify fd offset.
 *
 * @pre buf has cap > 0; fd supports pread.
 * @param int fd File descriptor.
 * @param char *buf Destination buffer.
 * @param size_t cap Buffer capacity.
 * @param off_t off File offset to read from.
 *
 * @return ssize_t Bytes stored, 0 on EOF/no data, -1 on error.
 * @post fd offset is unchanged; buf contains bytes without trailing newline.
 * @par Side Effects:
 *   Reads from fd via pread.
 * @par Threading and Reentrancy:
 *   Reentrant; suitable for concurrent readers on same fd.
 *
 * @note Used for sysfs temperature reads.
 * @anchor spec_c_read_line_at
 */
```

### 31) `c_write_full` (`util.h:70`)
```c
/**
 * @brief c_write_full: write an entire buffer to fd, handling partial writes.
 *
 * Loops on write() until all len bytes are written or an error occurs.
 *
 * @pre fd is writable; buf points to len readable bytes unless len==0.
 * @param int fd File descriptor.
 * @param const void *buf Data buffer.
 * @param size_t len Bytes to write.
 *
 * @return ssize_t len on success, -1 on write error or zero-length write result.
 * @post On success, all bytes written; on failure, partial write may have occurred.
 * @par Side Effects:
 *   Writes to fd and advances file offset.
 * @par Threading and Reentrancy:
 *   Reentrant; callers must serialize shared fd if needed.
 *
 * @note Treats write() returning 0 as error to avoid infinite loops.
 * @anchor spec_c_write_full
 */
```

### 32) `c_pwrite_full` (`util.h:92`)
```c
/**
 * @brief c_pwrite_full: write an entire buffer at offset using pwrite.
 *
 * Loops until len bytes are written at advancing offsets without changing fd offset.
 *
 * @pre fd supports pwrite; buf readable for len bytes.
 * @param int fd File descriptor.
 * @param const void *buf Data buffer.
 * @param size_t len Bytes to write.
 * @param off_t off Starting file offset.
 *
 * @return ssize_t len on success, -1 on error.
 * @post On success, len bytes written starting at off.
 * @par Side Effects:
 *   Writes to fd via pwrite.
 * @par Threading and Reentrancy:
 *   Reentrant; safe for offset-based concurrent writes to distinct regions.
 *
 * @note Used for sysfs attribute updates requiring offset 0.
 * @anchor spec_c_pwrite_full
 */
```

### 33) `c_atou_le3` (`util.h:114`)
```c
/**
 * @brief c_atou_le3: parse an unsigned decimal integer of length 1..3.
 *
 * Converts ASCII digits in buf[0..len-1] to unsigned int.
 *
 * @pre buf contains decimal digits; len is 1, 2, or 3.
 * @param const char *buf Digit buffer.
 * @param int len Number of digits to parse.
 *
 * @return unsigned int Parsed unsigned value.
 * @post No input mutation; returns numeric value of digits.
 * @par Side Effects:
 *   None.
 * @par Threading and Reentrancy:
 *   Pure/reentrant.
 *
 * @note Caller must ensure length and digit validity.
 * @anchor spec_c_atou_le3
 */
```

### 34) `c_utoa_le3_p` (`util.h:128`)
```c
/**
 * @brief c_utoa_le3_p: format unsigned integer <=999 as decimal ASCII.
 *
 * Writes 1-3 digits into buf and returns pointer past last digit; no NUL added.
 *
 * @pre buf has at least 3 writable bytes; num <= 999 expected.
 * @param unsigned int num Value to format.
 * @param char *buf Output buffer.
 *
 * @return char * Pointer one past last written digit.
 * @post buf contains decimal representation of num.
 * @par Side Effects:
 *   Writes to caller buffer.
 * @par Threading and Reentrancy:
 *   Reentrant.
 *
 * @note Used by temp/fan formatting paths.
 * @anchor spec_c_utoa_le3_p
 */
```

### 35) `u_stpcpy_len` (`path.h:38`)
```c
/**
 * @brief u_stpcpy_len: copy up to n bytes and return pointer to written end.
 *
 * Copies bytes from src to dst until n bytes copied or NUL encountered.
 *
 * @pre dst and src are valid pointers; regions do not overlap improperly; n>=0.
 * @param char *dst Destination buffer.
 * @param const char *src Source string/buffer.
 * @param size_t n Maximum bytes to copy.
 *
 * @return char * Pointer to dst + number of bytes copied.
 * @post dst contains copied bytes; no implicit NUL unless copied from src.
 * @par Side Effects:
 *   Writes to dst memory.
 * @par Threading and Reentrancy:
 *   Reentrant.
 *
 * @note Internal helper for path_sysfs_resolve.
 * @anchor spec_u_stpcpy_len
 */
```

### 36) `path_sysfs_resolve` (`path.h:55`)
```c
/**
 * @brief path_sysfs_resolve: resolve a sysfs glob-like path to a concrete device path.
 *
 * Copies filename into scratch buffer, replaces hwmon[0-9]* / thermal_zone[0-9]* segments
 * via glob(), and returns malloc'd resolved path or original filename on no-match.
 *
 * @pre filename is a NUL-terminated path; GLOB_BRACE patterns valid for host glob().
 * @param const char *filename Input sysfs path, possibly containing numeric wildcard segment.
 *
 * @return char * Resolved malloc'd path, or original filename pointer when unresolved/unchanged; may DIE on glob error.
 * @post Returned malloc'd path (if different) is owned by caller/process lifetime policy.
 * @par Side Effects:
 *   Calls glob/globfree, malloc/memcpy; may emit errors and DIE on glob failure.
 * @par Threading and Reentrancy:
 *   Not thread-safe if callers mutate returned global tables concurrently; uses no static mutable buffer.
 *
 * @note Only first hwmon/thermal_zone match is substituted.
 * @anchor spec_path_sysfs_resolve
 */
```
