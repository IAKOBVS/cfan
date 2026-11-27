/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 James Tirta Halim <tirtajames45 at gmail dot com> */

#include <stdlib.h>
#include <unistd.h>
#include <assert.h>
#include <fcntl.h>
#include <signal.h>
#include <time.h>

#include <sys/stat.h>

#include "path.h"
#include "cfan.h"
#include "macros.h"
#include "util.h"
#include "config.h"
#include "temp.h"
#include "step.h"
#include "table-temp.h"

#include "table-fans.generated.h"
#include "cpu.generated.h"

/**
 * @brief c_temp_fds: open read-only descriptors for c_table_temps sensors.
 * @brief c_fan_fds: open write-only descriptors for c_table_fans PWM outputs.
 * @brief c_sig_caught: flag set by c_sig_handler and polled by c_mainloop.
 * @brief c_sleeptime: nanosleep period derived from INTERVAL_UPDATE.
 * @brief temptospeed: active fan curve selected by CLI options.
 * @note Process-global state owned by cfan.c; tests inject fds/curves via the
 *   generated harness overlay.
 * @anchor spec_cfan_globals
 */
static int c_temp_fds[LEN(c_table_temps)];
static int c_fan_fds[LEN(c_table_fans)];
static volatile sig_atomic_t c_sig_caught;
static const struct timespec c_sleeptime = {INTERVAL_UPDATE, 0};

#define _(x) x

const unsigned char *temptospeed = FAN_CURVE_DEFAULT;

/**
 * @brief global_fd_temp_cpu: descriptor for the optional CPU temp output file.
 * @brief global_temp_cpu_old_sz: last formatted length, used to detect truncation.
 * @brief global_temp_cpu_max: latest CPU sensor reading for that output file.
 * @note Compiled only when CFAN_PRINT_TEMP_CPU is enabled.
 * @anchor spec_cfan_temp_cpu_globals
 */
#if CFAN_PRINT_TEMP_CPU
static int global_fd_temp_cpu = -1;
static unsigned int global_temp_cpu_old_sz = 0;
static unsigned int global_temp_cpu_max = 0;
#endif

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
unsigned int
c_temp_sysfs_max_get(void)
{
	unsigned int max = 0;
	unsigned int valid = 0;
	for (unsigned int i = 0, curr; i < LEN(c_table_temps); ++i) {
		curr = c_temp_fd_get(c_temp_fds[i]);
		if (unlikely(curr == (unsigned int)-1)) {
			DBG(fprintf(stderr, "%s:%d:%s: failed to get temperature from %s.\n", __FILE__, __LINE__, ASSERT_FUNC, c_table_temps[i]));
			continue;
		}
#if CFAN_PRINT_TEMP_CPU
		if (i == CFAN_TEMP_CPU_IDX)
			global_temp_cpu_max = curr;
#endif
		max = MAX(max, curr);
		++valid;
		DBG(fprintf(stderr, "%s:%d:%s: getting temperature: %d from %s.\n", __FILE__, __LINE__, ASSERT_FUNC, curr, c_table_temps[i]));
	}
	return (valid == 0) ? (unsigned int)-1 : max;
}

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
static ATTR_INLINE unsigned int
c_temp_max_get(void)
{
	unsigned int curr;
	unsigned int max = 0;
	unsigned int valid = 0;
	for (unsigned int i = 0; i < LEN(c_table_fn_temps); ++i) {
		curr = c_table_fn_temps[i]();
		if (unlikely(curr == (unsigned int)-1))
			continue;
		if (curr > max)
			max = curr;
		++valid;
	}
	if (unlikely(valid == 0))
		return (unsigned int)-1;
	DBG(fprintf(stderr, "%s:%d:%s: getting max temperature: %d.\n", __FILE__, __LINE__, ASSERT_FUNC, max));
	return max;
}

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
 * @note The returned line is always NUL-terminated by c_read_line.
 * @anchor spec_c_gets_len
 */
static int
c_gets_len(const char *filename, char *dst, unsigned int *dst_len)
{
	int fd = open(filename, O_RDONLY);
	if (unlikely(fd == -1))
		return -1;
	ssize_t read_sz = c_read_line(fd, dst, *dst_len);
	if (unlikely(read_sz == -1 || read_sz == 0)) {
		close(fd);
		return -1;
	}
	*dst_len = (unsigned int)read_sz;
	if (unlikely(close(fd) == -1))
		return -1;
	return 0;
}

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
static unsigned int
c_fanspeed_get(const char *filename)
{
	char fanspeed[8];
	unsigned int fanspeed_len = sizeof(fanspeed);
	if (unlikely(c_gets_len(filename, fanspeed, &fanspeed_len)) == -1)
		return (unsigned int)-1;
	return c_atou_le3(fanspeed, (int)fanspeed_len);
}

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
static unsigned int
c_fanspeed_max_get(void)
{
	unsigned int max = 0;
	unsigned int curr;
	for (unsigned int i = 0; i < LEN(c_table_fans); ++i) {
		curr = c_fanspeed_get(c_table_fans[i]);
		if (unlikely(curr == (unsigned int)-1))
			DIE_GRACEFUL();
		DBG(fprintf(stderr, "%s:%d:%s: getting fanspeed %d for fan %s.\n", __FILE__, __LINE__, ASSERT_FUNC, curr, c_table_fans[i]));
		if (curr > max)
			max = curr;
	}
	return max;
}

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
static int
c_puts_len(const char *filename, int oflag, const char *buf, unsigned int len, mode_t mode)
{
	int fd = open(filename, O_WRONLY | oflag, mode);
	if (unlikely(fd == -1))
		return -1;
	if (unlikely(c_write_full(fd, buf, len) != (ssize_t)len)) {
		close(fd);
		return -1;
	}
	if (unlikely(close(fd) == -1))
		return -1;
	return 0;
}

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
static ATTR_INLINE int
c_putchar(const char *filename, int oflag, char c)
{
	return c_puts_len(filename, oflag, &c, 1, 0);
}

/**
 * @brief PWM_ENABLE_FULLSPEED: sysfs value forcing full fan speed.
 * @brief PWM_ENABLE_MANUAL: sysfs value enabling manual PWM writes.
 * @brief PWM_ENABLE_AUTO: sysfs value restoring kernel fan control.
 * @anchor spec_PWM_ENABLE
 */
enum {
	PWM_ENABLE_FULLSPEED = '0',
	PWM_ENABLE_MANUAL = '1',
	PWM_ENABLE_AUTO = '2',
};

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
static ATTR_INLINE int
c_speeds_set(unsigned int speed)
{
	/* speed: 0-255 */
	char speeds[4];
	/* Convert speed to a string to pass to sysfs. */
	unsigned int speeds_len = c_utoa_le3_p(speed, speeds) - speeds;
	speeds[speeds_len] = '\n';
	++speeds_len;
#ifdef DEBUG
	if (unlikely((int)speed != atoi(speeds)))
		DIE_GRACEFUL(return -1);
#endif
	for (unsigned int i = 0; i < LEN(c_table_fans); ++i) {
		DBG(fprintf(stderr, "%s:%d:%s: setting speed: %s to fan %s.\n", __FILE__, __LINE__, ASSERT_FUNC, speeds, c_table_fans[i]));
		if (unlikely(c_pwrite_full(c_fan_fds[i], speeds, speeds_len, 0) != (ssize_t)speeds_len))
			DIE_GRACEFUL(return -1);
	}
	return 0;
}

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
static void
c_mode_setup()
{
	if (mkdir(CFAN_PATH, 0777) != 0)
		assert(errno == EEXIST);
	if (unlikely(c_puts_len(CFAN_PATH "/" CFAN_FILE_LOCK, O_CREAT | O_EXCL, "", 0, S_IRUSR | S_IWUSR) == -1)) {
		fprintf(stderr, "cfan: another instance is already running.\n");
		exit(EXIT_FAILURE);
	}
	if (temptospeed == c_table_temptospeed_med) {
		if (unlikely(c_puts_len(CFAN_PATH "/" CFAN_FILE_CURVE, O_CREAT | O_EXCL, S_LITERAL("medium\n"), S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH) == -1)) {
			fprintf(stderr, "cfan: can't write to %s.\n", CFAN_PATH "/" CFAN_FILE_CURVE);
			c_exit(EXIT_FAILURE);
		}
	} else if (temptospeed == c_table_temptospeed_high) {
		if (unlikely(c_puts_len(CFAN_PATH "/" CFAN_FILE_CURVE, O_CREAT | O_EXCL, S_LITERAL("high\n"), S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH) == -1)) {
			fprintf(stderr, "cfan: can't write to %s.\n", CFAN_PATH "/" CFAN_FILE_CURVE);
			c_exit(EXIT_FAILURE);
		}
	}
	if (unlikely(chmod(CFAN_PATH "/" CFAN_FILE_CURVE, S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH) == -1)) {
		fprintf(stderr, "cfan: can't chmod %s.\n", CFAN_PATH "/" CFAN_FILE_CURVE);
		c_exit(EXIT_FAILURE);
	}
}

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
static void
c_mode_cleanup()
{
	(void)unlink(CFAN_PATH "/" CFAN_FILE_CURVE);
	(void)unlink(CFAN_PATH "/" CFAN_FILE_LOCK);
	(void)rmdir(CFAN_PATH);
}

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
static void
c_cleanup(void)
{
	/* Set safe speed before restoring auto mode to avoid fan spike. */
	int fans_ok = 1;
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i)
		if (c_fan_fds[i] == -1) { fans_ok = 0; break; }
	if (fans_ok)
		if (unlikely(c_speeds_set(FANSPEED_DEFAULT) == -1))
			DIE_GRACEFUL();
	for (unsigned int i = 0; i < LEN(c_table_fans_enable); ++i) {
		/* Restore mode to auto. */
		if (unlikely(c_putchar(c_table_fans_enable[i], 0, PWM_ENABLE_AUTO) == -1))
			DIE_GRACEFUL();
	}
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i)
		if (c_fan_fds[i] != -1)
			close(c_fan_fds[i]);
	for (unsigned int i = 0; i < LEN(c_temp_fds); ++i)
		if (c_temp_fds[i] != -1)
			close(c_temp_fds[i]);
	c_mode_cleanup();
}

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
void
c_exit(int status)
{
	c_cleanup();
	abort();
}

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
static void
c_sig_handler(int signum)
{
	c_sig_caught = 1;
	(void)signum;
}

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
static void
c_sig_setup(void)
{
	if (unlikely(signal(SIGTERM, c_sig_handler) == SIG_ERR))
		DIE();
	if (unlikely(signal(SIGINT, c_sig_handler) == SIG_ERR))
		DIE();
	if (unlikely(signal(SIGHUP, c_sig_handler) == SIG_ERR))
		DIE();
}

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
static void
c_paths_sysfs_resolve(void)
{
	typedef struct {
		const char **data;
		const unsigned int len;
	} strlist_ty;
	/* Iterate through all the potential sysfs files. */
	const strlist_ty tables[] = {
		(strlist_ty) { c_table_fans,        LEN(c_table_fans)        },
		(strlist_ty) { c_table_fans_enable, LEN(c_table_fans_enable) },
		(strlist_ty) { c_table_temps,       LEN(c_table_temps)       },
	};
	/* Update hwmon/hwmon[0-9]* and thermal/thermal_zone[0-9]* to point to
	 * the real file, given that the number may change between reboots. */
	for (unsigned int i = 0; i < LEN(tables); ++i) {
		for (unsigned int j = 0; j < tables[i].len; ++j) {
			if (strstr(tables[i].data[j], "/sys/")) {
				char *p = path_sysfs_resolve(tables[i].data[j]);
				if (unlikely(p == NULL))
					DIE();
				if (p != tables[i].data[j]) {
					/* Set new path. */
					tables[i].data[j] = p;
					DBG(fprintf(stderr, "%s:%d:%s: %s doesn't exist, resolved to %s (which is malloc'd).\n", __FILE__, __LINE__, ASSERT_FUNC, tables[i].data[j], p));
				} else {
					DBG(fprintf(stderr, "%s:%d:%s: %s exists.\n", __FILE__, __LINE__, ASSERT_FUNC, p));
				}
			}
		}
	}
}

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
static void
c_fans_enable(void)
{
	for (unsigned int i = 0; i < LEN(c_table_fans_enable); ++i)
		if (unlikely(c_putchar(c_table_fans_enable[i], 0, PWM_ENABLE_MANUAL)))
			DIE_GRACEFUL();
}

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
void
c_init(void)
{
	c_paths_sysfs_resolve();
	memset(c_temp_fds, -1, LEN(c_temp_fds));
	memset(c_fan_fds, -1, LEN(c_fan_fds));
	for (unsigned int i = 0; i < LEN(c_table_temps); ++i) {
		unsigned int retry = 10;
		for (;;) {
			if (likely((c_temp_fds[i] = open(c_table_temps[i], O_RDONLY)) != -1))
				break;
			if (--retry == 0)
				DIE_GRACEFUL();
			nanosleep(&c_sleeptime, NULL);
		}
	}
	for (unsigned int i = 0; i < LEN(c_table_fans); ++i) {
		c_fan_fds[i] = open(c_table_fans[i], O_WRONLY);
		if (unlikely(c_fan_fds[i] == -1))
			DIE_GRACEFUL();
	}
	c_fans_enable();
}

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
static ATTR_INLINE unsigned int
c_speed_get(unsigned int temp)
{
	const unsigned int next_speed = temptospeed[temp];
	DBG(fprintf(stderr, "%s:%d:%s: geting curr_speed: %d.\n", __FILE__, __LINE__, ASSERT_FUNC, next_speed));
	/* Avoid updating if curr_speed has not changed. */
	return next_speed;
}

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
static int
c_temp_write(int fd, unsigned int temp, unsigned int *old_temp_len)
{
	char buf[8];
	unsigned int size = c_utoa_le3_p(temp, buf) - buf;
	/* Print milidegrees, like sysfs. */
	memcpy(buf + size, "000\n", 4);
	size += 4;
	if (unlikely(size != *old_temp_len)) {
		*old_temp_len = size;
		if (unlikely(ftruncate(fd, size) < 0)) {
			DIE_GRACEFUL();
			return -1;
		}
	}
	if (unlikely(c_pwrite_full(fd, buf, size, 0) != (ssize_t)size)) {
		DIE_GRACEFUL();
		return -1;
	}
	return 0;
}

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
static int
c_temp_cpu_init(void)
{
	int fd = open(CFAN_PATH "/" CFAN_FILE_TEMP_CPU, O_CREAT | O_WRONLY, S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH);
	if (unlikely(fd < 0)) {
		DIE_GRACEFUL();
		return -1;
	}
	if (unlikely(chmod(CFAN_PATH "/" CFAN_FILE_TEMP_CPU, S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH) == -1)) {
		fprintf(stderr, "nvspeed: can't chmod %s.\n", CFAN_PATH "/" CFAN_FILE_TEMP_CPU);
		DIE_GRACEFUL();
	}
	return fd;
}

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
static void
c_mainloop(void)
{
#if CFAN_PRINT_TEMP_CPU
	global_fd_temp_cpu = c_temp_cpu_init();
	unsigned int last_max_cpu = 0;
	unsigned int max_cpu = 0;
#endif
	/* Avoid underflow. */
	if (unlikely(STEPDOWN_MAX > temptospeed[0])) {
		fprintf(stderr, "%s:%d:%s: STEPDOWN_MAX (%d) must not be greater than the minimum fan curr_speed (%d).\n", __FILE__, __LINE__, ASSERT_FUNC, STEPDOWN_MAX, temptospeed[0]);
		DIE_GRACEFUL();
	}
	unsigned int last_speed = c_fanspeed_max_get();
	unsigned int curr_speed;
	unsigned int temp;
	unsigned int hot_secs = 0;
	for (; !c_sig_caught; ) {
		temp = c_temp_max_get();
		if (unlikely(temp == (unsigned int)-1))
			DIE_GRACEFUL();
#if CFAN_PRINT_TEMP_CPU
		max_cpu = global_temp_cpu_max;
		/* Write to tmpfs, if temp has changed */
		if (max_cpu != last_max_cpu) {
			c_temp_write(global_fd_temp_cpu, max_cpu, &global_temp_cpu_old_sz);
			last_max_cpu = max_cpu;
		}
#endif
		curr_speed = c_speed_get(temp);
		/* Avoid updating when not necessary. */
		if (curr_speed == last_speed)
			goto sleep;
		/* Get next step. */
		hot_secs = c_step_get(&curr_speed, last_speed, temp, hot_secs);
		last_speed = curr_speed;
		if (unlikely(c_speeds_set(curr_speed) == -1))
			DIE_GRACEFUL();
sleep:
		nanosleep(&c_sleeptime, NULL);
	}
}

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
static void
c_inits(void)
{
	for (unsigned int i = 0; i < LEN(c_table_fn_init); ++i)
		c_table_fn_init[i]();
}

/* clang-format off */

/**
 * @brief usage: CLI help text printed for --help and invalid options.
 * @note Global string assembled at compile time; tests capture stdout/stderr.
 * @anchor spec_usage
 */
const char *usage = _("Usage: cfan [OPTIONS]...\n")
                    _("Options:\n")
                    _("  --help\n")
                    _("    Show this help.\n")
                    _("  --medium\n")
                    _("    Medium fan speed.\n")
                    _("  --high\n")
                    _("    High fan speed.\n");

/* clang-format on */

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
int
main(int argc, char **argv)
{
	if (argc == 2) {
		if (!strcmp(argv[1], "--help")) {
			printf("%s", usage);
			exit(EXIT_SUCCESS);
		} else if (!strcmp(argv[1], "--medium")) {
			printf("cfan: using medium fan speed.\n");
			temptospeed = c_table_temptospeed_med;
		} else if (!strcmp(argv[1], "--high")) {
			printf("cfan: using high fan speed.\n");
			temptospeed = c_table_temptospeed_high;
		} else {
			fprintf(stderr, "%s", usage);
			exit(EXIT_FAILURE);
		}
	}
	c_sig_setup();
	c_mode_setup();
	c_inits();
	c_mainloop();
	c_cleanup();
	return EXIT_SUCCESS;
}

