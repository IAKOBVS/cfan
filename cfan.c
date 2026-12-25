/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 James Tirta Halim <tirtajames45 at gmail dot com> */

#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <time.h>

#include <sys/file.h>
#include <sys/stat.h>

#include "path.h"
#include "cfan.h"
#include "macros.h"
#include "util.h"
#include "config.h"
#if CFAN_TEMP_GPU_BFS || CFAN_TEMP_CPU_BFS
#	include "binaryfs.h"
#endif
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
/* Held for the process lifetime so the advisory lock stays owned. */
static int c_lock_fd = -1;
#if CFAN_TEMP_GPU_BFS
static bfs_reader_ty c_gpu_bfs_reader;
static uint64_t c_gpu_bfs_last_seq;
static unsigned int c_gpu_bfs_stale_ticks;
#endif
#if CFAN_TEMP_CPU_BFS
static bfs_writer_ty c_cpu_bfs_writer;
#endif
static volatile sig_atomic_t c_sig_caught;
static const struct timespec c_sleeptime = {INTERVAL_UPDATE, 0};

#define _(x) x

const unsigned char *temptospeed = FAN_CURVE_DEFAULT;
static unsigned int temptospeed_len = LEN(FAN_CURVE_DEFAULT);

#if CFAN_TEMP_CPU_BFS
/**
 * @brief c_cpu_bfs_init: record the binaryfs CPU temperature counter path.
 *
 * bfs_writer_open only records the path; the counter file is attached or
 * created lazily by the first successful write. Idempotent: -EBUSY from an
 * already-open handle is ignored so init hooks may run more than once.
 *
 * @pre CFAN_CPU_BFS_PATH is a NUL-terminated path shorter than BFS_PATH_MAX.
 *
 * @return void No value is returned on success.
 * @post On success, c_cpu_bfs_writer is ready for bfs_write.
 * @par Side Effects:
 *   May terminate the process on an invalid path.
 * @par Threading and Reentrancy:
 *   Startup-only; not thread-safe.
 *
 * @anchor spec_c_cpu_bfs_init
 */
void
c_cpu_bfs_init(void)
{
	CFAN_ASSERT(strlen(CFAN_CPU_BFS_PATH) < BFS_PATH_MAX);
	int rc = bfs_writer_open(&c_cpu_bfs_writer, CFAN_CPU_BFS_PATH);
	if (rc == -EBUSY)
		return; /* already initialised */
	if (unlikely(rc)) {
		errno = -rc;
		DIE_GRACEFUL();
	}
	CFAN_ASSERT(c_cpu_bfs_writer.map.path[0] != '\0');
}

/**
 * @brief c_temp_cpu_bfs_write: publish the CPU temperature and advance seq.
 *
 * Every successful call advances the binaryfs sequence so readers can use an
 * unchanged seq as a stalled-writer heartbeat. Write errors are logged and
 * retried on later loop iterations; fan control is never aborted for them.
 *
 * @pre c_cpu_bfs_init has run.
 * @param unsigned int temp CPU temperature in whole degrees Celsius.
 *
 * @return void No value is returned.
 * @post On success the counter holds temp and seq advanced; on failure the
 *   previous counter value remains readable.
 * @par Side Effects:
 *   Lazily creates/attaches the counter file; may emit debug output.
 * @par Threading and Reentrancy:
 *   Not thread-safe; owned by the single control loop.
 *
 * @anchor spec_c_temp_cpu_bfs_write
 */
static void
c_temp_cpu_bfs_write(unsigned int temp)
{
	const int rc = bfs_write(&c_cpu_bfs_writer, (int64_t)temp);
	if (unlikely(rc))
		DBG(fprintf(stderr, "%s:%d:%s: failed to publish CPU temperature: error %d.\n", __FILE__, __LINE__, ASSERT_FUNC, rc));
}
#endif /* CFAN_TEMP_CPU_BFS */

/**
 * @brief c_temp_sysfs_max_get: read all configured sysfs temperature sensors and return the maximum.
 *
 * Iterates c_temp_fds/c_table_temps, reads each temperature via c_temp_fd_get,
 * and tracks the maximum valid reading.
 *
 * @pre c_temp_fds has been initialized by c_init; c_table_temps entries correspond to c_temp_fds.
 *
 * @return unsigned int Maximum valid temperature in degrees C, or (unsigned int)-1 if no sensor could be read.
 * @post On success, returns max of valid readings; failed sensors are skipped with debug logging.
 * @par Side Effects:
 *   Reads from sysfs file descriptors; may publish the configured CPU sensor
 *   value through binaryfs; may write debug output to stderr.
 * @par Threading and Reentrancy:
 *   Not thread-safe; reads/writes process-global state and shared fds.
 *
 * @note A single failed sensor does not abort the scan; all-failure returns -1.
 * @anchor spec_c_temp_sysfs_max_get
 */
unsigned int
c_temp_sysfs_max_get(void)
{
	CFAN_ASSERT(LEN(c_temp_fds) == LEN(c_table_temps));
#if CFAN_TEMP_CPU_BFS
	CFAN_ASSERT(CFAN_TEMP_CPU_IDX < LEN(c_table_temps));
	unsigned int cpu_temp = 0;
	int cpu_valid = 0;
#endif
	unsigned int max = 0;
	unsigned int valid = 0;
	for (unsigned int i = 0, curr; i < LEN(c_table_temps); ++i) {
		CFAN_ASSERT(c_temp_fds[i] >= -1);
		curr = c_temp_fd_get(c_temp_fds[i]);
		if (unlikely(curr == (unsigned int)-1)) {
			DBG(fprintf(stderr, "%s:%d:%s: failed to get temperature from %s.\n", __FILE__, __LINE__, ASSERT_FUNC, c_table_temps[i]));
			continue;
		}
		max = MAX(max, curr);
		++valid;
#if CFAN_TEMP_CPU_BFS
		if (i == CFAN_TEMP_CPU_IDX) {
			cpu_temp = curr;
			cpu_valid = 1;
		}
#endif
		DBG(fprintf(stderr, "%s:%d:%s: getting temperature: %d from %s.\n", __FILE__, __LINE__, ASSERT_FUNC, curr, c_table_temps[i]));
	}
#if CFAN_TEMP_CPU_BFS
	if (cpu_valid)
		c_temp_cpu_bfs_write(cpu_temp);
#endif
	return (valid == 0) ? (unsigned int)-1 : max;
}

#if CFAN_TEMP_GPU_BFS
/**
 * @brief c_gpu_bfs_init: open the binaryfs GPU temperature counter and wait for nvspeed.
 *
 * Calls bfs_reader_open, then retries the non-blocking read for up to 10
 * attempts one INTERVAL_UPDATE apart (the same startup grace c_init gives
 * sysfs sensors). If nvspeed never appears it returns and cfan keeps running
 * with the remaining temperature sources. The call is idempotent (-EBUSY from
 * an already-open handle is ignored), so init hooks may run more than once.
 * A bad path is fatal via DIE_GRACEFUL.
 *
 * @pre CFAN_GPU_BFS_PATH is a NUL-terminated path of at most BFS_PATH_MAX bytes.
 *
 * @return void No value is returned on success.
 * @post On success, c_gpu_bfs_reader is ready for bfs_read_weak_seq.
 * @par Side Effects:
 *   May sleep up to nine seconds at startup, print diagnostics, and terminate
 *   the process on an invalid path.
 * @par Threading and Reentrancy:
 *   Startup-only; not thread-safe.
 *
 * @note Called through c_table_fn_init; stops waiting when c_sig_caught is set.
 * @anchor spec_c_gpu_bfs_init
 */
void
c_gpu_bfs_init(void)
{
	CFAN_ASSERT(strlen(CFAN_GPU_BFS_PATH) < BFS_PATH_MAX);
	int rc = bfs_reader_open(&c_gpu_bfs_reader, CFAN_GPU_BFS_PATH);
	if (rc == -EBUSY)
		return; /* already initialised */
	if (unlikely(rc)) {
		errno = -rc;
		DIE_GRACEFUL();
	}
	CFAN_ASSERT(c_gpu_bfs_reader.map.path[0] != '\0');
	c_gpu_bfs_last_seq = 0;
	c_gpu_bfs_stale_ticks = 0;
	unsigned int retry = 10;
	for (;;) {
		int64_t value;
		uint64_t seq;
		if (bfs_read_weak_seq(&c_gpu_bfs_reader, &value, &seq))
			return;
		if (--retry == 0 || c_sig_caught)
			return;
		nanosleep(&c_sleeptime, NULL);
	}
}

/**
 * @brief c_temp_gpu_bfs_get: read the last GPU temperature and heartbeat from binaryfs.
 *
 * Uses bfs_read_weak_seq, which never blocks: it returns the last value and
 * seq published by nvspeed, or false while the counter is unavailable. An
 * unchanged seq for CFAN_GPU_BFS_STALE_TICKS consecutive calls means nvspeed
 * stopped or hung, and the source is treated as unavailable. Values outside
 * the active fan-curve range are rejected so c_speed_get cannot index out of
 * bounds.
 *
 * @pre c_gpu_bfs_init has run.
 *
 * @return unsigned int Temperature in whole degrees C, or (unsigned int)-1
 *   when unavailable, stale, or out of range.
 * @post Updates the cached last seq and stale counter; otherwise no state
 *   mutation beyond the reader's lazy attach/revalidate.
 * @par Side Effects:
 *   May open or mmap the counter on first use; sets errno on failure.
 * @par Threading and Reentrancy:
 *   Not thread-safe; owned by the single control loop.
 *
 * @note Never waits for nvspeed to appear.
 * @anchor spec_c_temp_gpu_bfs_get
 */
unsigned int
c_temp_gpu_bfs_get(void)
{
	/* c_gpu_bfs_init records the path before any read is attempted. */
	CFAN_ASSERT(c_gpu_bfs_reader.map.path[0] != '\0');
	int64_t value;
	uint64_t seq;
	if (unlikely(!bfs_read_weak_seq(&c_gpu_bfs_reader, &value, &seq)))
		return (unsigned int)-1;
	if (seq == c_gpu_bfs_last_seq) {
		if (++c_gpu_bfs_stale_ticks >= CFAN_GPU_BFS_STALE_TICKS) {
			CFAN_ASSERT(c_gpu_bfs_stale_ticks >= CFAN_GPU_BFS_STALE_TICKS);
			return (unsigned int)-1;
		}
	} else {
		c_gpu_bfs_last_seq = seq;
		c_gpu_bfs_stale_ticks = 0;
	}
	if (unlikely(value < 0) || unlikely(value >= (int64_t)LEN(c_table_temptospeed_med))) {
		return (unsigned int)-1;
	}
	CFAN_ASSERT(seq == c_gpu_bfs_last_seq);
	CFAN_ASSERT(value >= 0 && value < (int64_t)LEN(c_table_temptospeed_med));
	return (unsigned int)value;
}
#endif /* CFAN_TEMP_GPU_BFS */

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
	CFAN_ASSERT(LEN(c_table_fn_temps) > 0);
	unsigned int curr;
	unsigned int max = 0;
	unsigned int valid = 0;
	for (unsigned int i = 0; i < LEN(c_table_fn_temps); ++i) {
		CFAN_ASSERT(c_table_fn_temps[i] != NULL);
		curr = c_table_fn_temps[i]();
		if (unlikely(curr == (unsigned int)-1))
			continue;
		if (curr > max)
			max = curr;
		++valid;
	}
	if (unlikely(valid == 0))
		return (unsigned int)-1;
	CFAN_ASSERT(max != (unsigned int)-1);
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
	CFAN_ASSERT(filename != NULL);
	CFAN_ASSERT(dst != NULL);
	CFAN_ASSERT(dst_len != NULL);
	/* c_read_line requires a non-empty destination buffer. */
	CFAN_ASSERT(*dst_len > 0);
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
	CFAN_ASSERT(filename != NULL);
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
	CFAN_ASSERT(LEN(c_table_fans) > 0);
	unsigned int max = 0;
	unsigned int curr;
	for (unsigned int i = 0; i < LEN(c_table_fans); ++i) {
		CFAN_ASSERT(c_table_fans[i] != NULL);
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
	CFAN_ASSERT(filename != NULL);
	CFAN_ASSERT(buf != NULL || len == 0);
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

/* Best-effort variant of c_speeds_set: returns -1 instead of terminating. */
static ATTR_INLINE int
c_speeds_write(unsigned int speed)
{
	/* speed: 0-255 */
	CFAN_ASSERT(speed <= 255);
	char speeds[4];
	/* Convert speed to a string to pass to sysfs. */
	unsigned int speeds_len = c_utoa_le3_p(speed, speeds) - speeds;
	CFAN_ASSERT(speeds_len >= 1 && speeds_len <= 3);
	speeds[speeds_len] = '\n';
	++speeds_len;
	for (unsigned int i = 0; i < LEN(c_table_fans); ++i) {
		CFAN_ASSERT(c_fan_fds[i] >= -1);
		DBG(fprintf(stderr, "%s:%d:%s: setting speed: %s to fan %s.\n", __FILE__, __LINE__, ASSERT_FUNC, speeds, c_table_fans[i]));
		if (unlikely(c_pwrite_full(c_fan_fds[i], speeds, speeds_len, 0) != (ssize_t)speeds_len))
			return -1;
	}
	return 0;
}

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
	CFAN_ASSERT(speed <= 255);
#ifdef DEBUG
	/* speed: 0-255 */
	char speeds[4];
	unsigned int speeds_len = c_utoa_le3_p(speed, speeds) - speeds;
	speeds[speeds_len] = '\0';
	if (unlikely((int)speed != atoi(speeds)))
		DIE_GRACEFUL(return -1);
#endif
	if (unlikely(c_speeds_write(speed) == -1))
		DIE_GRACEFUL(return -1);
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
	CFAN_ASSERT(temptospeed != NULL);
	if (mkdir(CFAN_PATH, 0777) != 0)
		CFAN_ASSERT(errno == EEXIST);
	/* Never follow a planted symlink: root would create, chmod, and unlink
	 * files in an attacker-chosen directory. */
	struct stat st;
	if (unlikely(lstat(CFAN_PATH, &st) != 0 || !S_ISDIR(st.st_mode))) {
		fprintf(stderr, "cfan: %s is not a real directory.\n", CFAN_PATH);
		exit(EXIT_FAILURE);
	}
	/* An existing lock file is only a stale leftover: the advisory lock,
	 * not the file's existence, decides whether an instance is running. */
	if (c_lock_fd != -1) {
		close(c_lock_fd);
		c_lock_fd = -1;
	}
	int lock_fd = open(CFAN_PATH "/" CFAN_FILE_LOCK, O_CREAT | O_EXCL | O_RDWR | O_NOFOLLOW, S_IRUSR | S_IWUSR);
	if (lock_fd == -1 && errno == EEXIST)
		lock_fd = open(CFAN_PATH "/" CFAN_FILE_LOCK, O_RDWR | O_NOFOLLOW);
	if (lock_fd == -1 || flock(lock_fd, LOCK_EX | LOCK_NB) == -1) {
		if (lock_fd != -1)
			close(lock_fd);
		fprintf(stderr, "cfan: another instance is already running.\n");
		exit(EXIT_FAILURE);
	}
	c_lock_fd = lock_fd;
	const char *curve = NULL;
	unsigned int curve_len = 0;
	if (temptospeed == c_table_temptospeed_med) {
		curve = "medium\n";
		curve_len = 7;
	} else if (temptospeed == c_table_temptospeed_high) {
		curve = "high\n";
		curve_len = 5;
	}
	int curve_fd = -1;
	if (curve != NULL) {
		curve_fd = open(CFAN_PATH "/" CFAN_FILE_CURVE, O_CREAT | O_EXCL | O_WRONLY | O_NOFOLLOW, S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH);
		if (unlikely(curve_fd == -1
		    || c_write_full(curve_fd, curve, curve_len) != (ssize_t)curve_len)) {
			if (curve_fd != -1)
				close(curve_fd);
			fprintf(stderr, "cfan: can't write to %s.\n", CFAN_PATH "/" CFAN_FILE_CURVE);
			c_exit(EXIT_FAILURE);
		}
	} else {
		curve_fd = open(CFAN_PATH "/" CFAN_FILE_CURVE, O_RDONLY | O_NOFOLLOW);
	}
	/* chmod through the fd so a swapped path cannot redirect it. */
	if (unlikely(curve_fd == -1 || fchmod(curve_fd, S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH) == -1)) {
		if (curve_fd != -1)
			close(curve_fd);
		fprintf(stderr, "cfan: can't chmod %s.\n", CFAN_PATH "/" CFAN_FILE_CURVE);
		c_exit(EXIT_FAILURE);
	}
	if (unlikely(close(curve_fd) == -1)) {
		fprintf(stderr, "cfan: can't close %s.\n", CFAN_PATH "/" CFAN_FILE_CURVE);
		c_exit(EXIT_FAILURE);
	}
}

/**
 * @brief c_mode_cleanup: remove cfan runtime files (curve, lock, CPU counter).
 *
 * Best-effort unlinks curve/lock/CPU counter files and removes CFAN_PATH directory.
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
	CFAN_ASSERT(CFAN_PATH[0] != '\0');
	struct stat st;
	const int real_dir = lstat(CFAN_PATH, &st) == 0 && S_ISDIR(st.st_mode);
	if (real_dir) {
		(void)unlink(CFAN_PATH "/" CFAN_FILE_CURVE);
		(void)unlink(CFAN_PATH "/" CFAN_FILE_LOCK);
#if CFAN_TEMP_CPU_BFS
		(void)unlink(CFAN_CPU_BFS_PATH);
#endif
	}
	if (c_lock_fd != -1) {
		close(c_lock_fd);
		c_lock_fd = -1;
	}
	if (real_dir)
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
 * @post Fans restored toward safe/auto state when possible; fds closed; runtime files always removed.
 * @par Side Effects:
 *   Writes sysfs controls, closes fds, filesystem cleanup.
 * @par Threading and Reentrancy:
 *   Not thread-safe; mutates global fd arrays and process state.
 *
 * @note Safe default speed is applied before switching to AUTO to avoid fan spikes.
 * @note Best-effort: write failures are ignored so cleanup never re-enters through
 *   DIE_GRACEFUL/c_exit (which would recurse until stack overflow).
 * @anchor spec_c_cleanup
 */
static void
c_cleanup(void)
{
	CFAN_ASSERT(LEN(c_fan_fds) == LEN(c_table_fans));
	CFAN_ASSERT(LEN(c_temp_fds) == LEN(c_table_temps));
	/* Set safe speed before restoring auto mode to avoid fan spike. */
	int fans_ok = 1;
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i) {
		CFAN_ASSERT(c_fan_fds[i] >= -1);
		if (c_fan_fds[i] == -1) { fans_ok = 0; break; }
	}
	if (fans_ok)
		(void)c_speeds_write(FANSPEED_DEFAULT);
	for (unsigned int i = 0; i < LEN(c_table_fans_enable); ++i)
		/* Restore mode to auto, best effort. */
		(void)c_putchar(c_table_fans_enable[i], 0, PWM_ENABLE_AUTO);
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i) {
		CFAN_ASSERT(c_fan_fds[i] >= -1);
		if (c_fan_fds[i] != -1)
			close(c_fan_fds[i]);
	}
	for (unsigned int i = 0; i < LEN(c_temp_fds); ++i) {
		CFAN_ASSERT(c_temp_fds[i] >= -1);
		if (c_temp_fds[i] != -1)
			close(c_temp_fds[i]);
	}
#if CFAN_TEMP_GPU_BFS
	bfs_reader_close(&c_gpu_bfs_reader);
#endif
#if CFAN_TEMP_CPU_BFS
	bfs_writer_close(&c_cpu_bfs_writer);
#endif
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
	for (unsigned int i = 0; i < LEN(c_table_fans_enable); ++i) {
		CFAN_ASSERT(c_table_fans_enable[i] != NULL);
		if (unlikely(c_putchar(c_table_fans_enable[i], 0, PWM_ENABLE_MANUAL)))
			DIE_GRACEFUL();
	}
}

/**
 * @brief c_fds_reset: mark every entry of the fd tables as unopened.
 *
 * The fd tables are static, so they start zero-initialised and fd 0 would be
 * treated as an opened descriptor by c_cleanup. Fill them with the -1 sentinel
 * before any path that can reach c_exit/c_cleanup.
 *
 * @pre c_temp_fds and c_fan_fds are statically sized like their config tables.
 *
 * @return void No value is returned.
 * @post Every fd table entry is -1.
 * @par Side Effects:
 *   Writes the global fd tables.
 * @par Threading and Reentrancy:
 *   Startup/shutdown-only; not thread-safe.
 *
 * @anchor spec_c_fds_reset
 */
static void
c_fds_reset(void)
{
	memset(c_temp_fds, -1, sizeof(c_temp_fds));
	memset(c_fan_fds, -1, sizeof(c_fan_fds));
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
	CFAN_ASSERT(LEN(c_temp_fds) == LEN(c_table_temps));
	CFAN_ASSERT(LEN(c_fan_fds) == LEN(c_table_fans));
	c_paths_sysfs_resolve();
	c_fds_reset();
	for (unsigned int i = 0; i < LEN(c_table_temps); ++i) {
		CFAN_ASSERT(c_table_temps[i] != NULL);
		unsigned int retry = 10;
		for (;;) {
			if (likely((c_temp_fds[i] = open(c_table_temps[i], O_RDONLY)) != -1))
				break;
			if (--retry == 0)
				DIE_GRACEFUL();
			CFAN_ASSERT(retry > 0);
			nanosleep(&c_sleeptime, NULL);
		}
		CFAN_ASSERT(c_temp_fds[i] >= 0);
	}
	for (unsigned int i = 0; i < LEN(c_table_fans); ++i) {
		CFAN_ASSERT(c_table_fans[i] != NULL);
		c_fan_fds[i] = open(c_table_fans[i], O_WRONLY);
		if (unlikely(c_fan_fds[i] == -1))
			DIE_GRACEFUL();
		CFAN_ASSERT(c_fan_fds[i] >= 0);
	}
	c_fans_enable();
}

/**
 * @brief c_speed_get: select target fan speed from the active curve for a temperature.
 *
 * Returns temptospeed[temp] as the next desired fan speed, clamping temp to
 * the last curve entry so malformed sensor values cannot index out of bounds.
 *
 * @pre temptospeed has temptospeed_len entries.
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
	CFAN_ASSERT(temptospeed != NULL);
	CFAN_ASSERT(temptospeed_len > 0);
	/* Clamp malformed sensor values to the last active curve entry. */
	if (unlikely(temp >= temptospeed_len))
		temp = temptospeed_len - 1;
	CFAN_ASSERT(temp < temptospeed_len);
	const unsigned int next_speed = temptospeed[temp];
	DBG(fprintf(stderr, "%s:%d:%s: geting curr_speed: %d.\n", __FILE__, __LINE__, ASSERT_FUNC, next_speed));
	/* Avoid updating if curr_speed has not changed. */
	return next_speed;
}

/**
 * @brief c_mainloop: run cfan temperature sampling and fan control loop.
 *
 * Validates ramp config, then repeatedly reads max temp, computes and ramps
 * speed, updates fans when needed, and sleeps.
 *
 * @pre c_init completed; active fan curve and fd tables valid.
 *
 * @return void No value is returned.
 * @post Returns when c_sig_caught becomes set.
 * @par Side Effects:
 *   Reads sysfs temps, writes fan speeds, sleeps, debug logging, may terminate.
 * @par Threading and Reentrancy:
 *   Not thread-safe; owns main control-loop global state.
 *
 * @note Ramping uses c_step_get with SPIKE_MAX/SPIKE_TEMP_MAX hysteresis behavior.
 * @anchor spec_c_mainloop
 */
static void
c_mainloop(void)
{
	CFAN_ASSERT(temptospeed != NULL);
	CFAN_ASSERT(LEN(c_table_temptospeed_med) > 0);
	/* Avoid underflow. */
	if (unlikely(STEPDOWN_MAX > temptospeed[0])) {
		fprintf(stderr, "%s:%d:%s: STEPDOWN_MAX (%d) must not be greater than the minimum fan curr_speed (%d).\n", __FILE__, __LINE__, ASSERT_FUNC, STEPDOWN_MAX, temptospeed[0]);
		DIE_GRACEFUL();
	}
	unsigned int last_speed = c_fanspeed_max_get();
	CFAN_ASSERT(last_speed <= 255);
	unsigned int curr_speed;
	unsigned int temp;
	unsigned int hot_secs = 0;
	for (; !c_sig_caught; ) {
		temp = c_temp_max_get();
		if (unlikely(temp == (unsigned int)-1))
			DIE_GRACEFUL();
		curr_speed = c_speed_get(temp);
		CFAN_ASSERT(curr_speed <= 255);
		/* Avoid updating when not necessary. */
		if (curr_speed == last_speed)
			goto sleep;
		/* Get next step. */
		hot_secs = c_step_get(&curr_speed, last_speed, temp, hot_secs);
		CFAN_ASSERT(curr_speed <= 255);
		CFAN_ASSERT(hot_secs <= SPIKE_MAX + 1);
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
	for (unsigned int i = 0; i < LEN(c_table_fn_init); ++i) {
		CFAN_ASSERT(c_table_fn_init[i] != NULL);
		c_table_fn_init[i]();
	}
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
			temptospeed_len = LEN(c_table_temptospeed_med);
		} else if (!strcmp(argv[1], "--high")) {
			printf("cfan: using high fan speed.\n");
			temptospeed = c_table_temptospeed_high;
			temptospeed_len = LEN(c_table_temptospeed_high);
		} else {
			fprintf(stderr, "%s", usage);
			exit(EXIT_FAILURE);
		}
	}
	/* c_mode_setup can fail into c_exit, so install the fd sentinels first. */
	c_fds_reset();
	c_sig_setup();
	c_mode_setup();
	c_inits();
	c_mainloop();
	c_cleanup();
	return EXIT_SUCCESS;
}

