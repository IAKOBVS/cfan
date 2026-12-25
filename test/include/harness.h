#ifndef CFAN_TEST_HARNESS_H
#define CFAN_TEST_HARNESS_H 1

#include "config.h"
#include "macros.h"
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <regex.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#if HAS_ATTRIBUTE(unused)
#	define TEST_UNUSED __attribute__((unused))
#else
#	define TEST_UNUSED
#endif

static unsigned int tests_run;
static unsigned int tests_failed;
static volatile sig_atomic_t *wrap_nanosleep_flag;
static void (*wrap_nanosleep_hook)(void);

#define TEST(name)                                                          \
	do {                                                                \
		const unsigned int failed_before = tests_failed;             \
		++tests_run;                                                \
		name();                                                         \
		if (tests_failed == failed_before)                            \
			printf("  PASS %s\n", #name);                          \
		else                                                            \
			tests_failed = failed_before + 1;                      \
	} while (0)

#define CHECK(cond, msg) do { if (!(cond)) fail(msg); } while (0)

static TEST_UNUSED void
fail(const char *msg)
{
	fprintf(stderr, "  FAIL %s\n", msg); fprintf(stderr,"FAIL_MSG:%s\n",msg);
	++tests_failed;
}

/* Test-local syscall interposition. Wrappers default to the real call. */
extern int __real_access(const char *, int);
extern int __real_glob(const char *, int, int (*)(const char *, int), glob_t *);
extern int __real_open(const char *, int, ...);
extern int __real_mkdir(const char *, mode_t);
extern int __real_close(int);
extern int __real_chmod(const char *, mode_t);
extern int __real_fchmod(int, mode_t);
extern int __real_regcomp(regex_t *, const char *, int);
extern void *__real_malloc(size_t);
extern int __real_nanosleep(const struct timespec *, struct timespec *);
extern void *__real_calloc(size_t, size_t);

typedef void (*test_sighandler)(int);
extern test_sighandler __real_signal(int, test_sighandler);
extern ssize_t __real_read(int, void *, size_t);
extern ssize_t __real_pread(int, void *, size_t, off_t);
extern ssize_t __real_write(int, const void *, size_t);
extern ssize_t __real_pwrite(int, const void *, size_t, off_t);

static const char *wrap_access_fail_path;
static int wrap_access_errno = ENOENT;
static int wrap_glob_mode;
static const char *wrap_glob_result;
static const char *wrap_open_fail_path;
static int wrap_open_fail_left;
static int wrap_open_errno = ENOENT;
static int wrap_open_log_fd = -1;
static void (*wrap_open_hook)(const char *path);
static TEST_UNUSED int child_log_fd = -1;
static int wrap_signal_fail_at;
static int wrap_signal_errno = EINVAL;
static int wrap_nanosleep_mode;
static int wrap_calloc_fail;
static int wrap_close_fail_left;
static int wrap_mkdir_fail;
static const char *wrap_chmod_fail_path;
static int wrap_fchmod_fail;
static int wrap_malloc_fail;
static int wrap_regcomp_fail;
static int inject_read_eintr;
static int inject_read_err;
static int inject_pread_eintr;
static int inject_write_mode;
static int inject_pwrite_mode;

int
__wrap_access(const char *path, int mode)
{
	if (wrap_access_fail_path && !strcmp(path, wrap_access_fail_path)) {
		errno = wrap_access_errno;
		return -1;
	}
	return __real_access(path, mode);
}

int
__wrap_glob(const char *pattern, int flags, int (*errfunc)(const char *, int), glob_t *pglob)
{
	(void)pattern;
	(void)flags;
	(void)errfunc;
	if (wrap_glob_mode == 0)
		return __real_glob(pattern, flags, errfunc, pglob);
	memset(pglob, 0, sizeof(*pglob));
	if (wrap_glob_mode == 1) {
		const char *found = wrap_glob_result ? wrap_glob_result : "/tmp/opencode/fake-resolved";
		pglob->gl_pathc = 1;
		/* __real_malloc: never consume a test's malloc-failure injection. */
		pglob->gl_pathv = __real_malloc(2 * sizeof(char *));
		if (pglob->gl_pathv == NULL)
			return GLOB_NOSPACE;
		pglob->gl_pathv[0] = strdup(found);
		pglob->gl_pathv[1] = NULL;
		if (pglob->gl_pathv[0] == NULL) {
			free(pglob->gl_pathv);
			pglob->gl_pathv = NULL;
			return GLOB_NOSPACE;
		}
		return 0;
	}
	if (wrap_glob_mode == 2)
		return GLOB_NOMATCH;
	errno = ENOMEM;
	return GLOB_NOSPACE;
}

int
__wrap_open(const char *path, int flags, ...)
{
	va_list ap;
	va_start(ap, flags);
	mode_t mode = (flags & O_CREAT) ? va_arg(ap, mode_t) : 0;
	va_end(ap);
	if (wrap_open_fail_path && !strcmp(path, wrap_open_fail_path)) {
		if (wrap_open_log_fd != -1)
			(void)write(wrap_open_log_fd, "x", 1);
		if (wrap_open_fail_left != 0) {
			if (wrap_open_fail_left > 0)
				--wrap_open_fail_left;
			errno = wrap_open_errno;
			return -1;
		}
	}
	int fd = __real_open(path, flags, mode);
	if (fd != -1 && wrap_open_hook != NULL)
		wrap_open_hook(path);
	return fd;
}

test_sighandler
__wrap_signal(int sig, test_sighandler handler)
{
	if (wrap_signal_fail_at > 0 && --wrap_signal_fail_at == 0) {
		errno = wrap_signal_errno;
		return SIG_ERR;
	}
	return __real_signal(sig, handler);
}

int
__wrap_nanosleep(const struct timespec *req, struct timespec *rem)
{
	if (wrap_nanosleep_mode) {
		if (wrap_nanosleep_hook != NULL)
			wrap_nanosleep_hook();
		if (wrap_nanosleep_mode == 2 && wrap_nanosleep_flag != NULL)
			*wrap_nanosleep_flag = 1;
		return 0;
	}
	return __real_nanosleep(req, rem);
}

void *
__wrap_calloc(size_t count, size_t size)
{
	if (wrap_calloc_fail) {
		wrap_calloc_fail = 0;
		errno = ENOMEM;
		return NULL;
	}
	return __real_calloc(count, size);
}

int
__wrap_mkdir(const char *path, mode_t mode)
{
	if (wrap_mkdir_fail) {
		wrap_mkdir_fail = 0;
		errno = EACCES;
		return -1;
	}
	return __real_mkdir(path, mode);
}

int
__wrap_close(int fd)
{
	if (wrap_close_fail_left != 0) {
		if (wrap_close_fail_left > 0)
			--wrap_close_fail_left;
		errno = EIO;
		return -1;
	}
	return __real_close(fd);
}

int
__wrap_chmod(const char *path, mode_t mode)
{
	if (wrap_chmod_fail_path && !strcmp(path, wrap_chmod_fail_path)) {
		errno = EIO;
		return -1;
	}
	return __real_chmod(path, mode);
}

int
__wrap_fchmod(int fd, mode_t mode)
{
	if (wrap_fchmod_fail) {
		wrap_fchmod_fail = 0;
		errno = EIO;
		return -1;
	}
	return __real_fchmod(fd, mode);
}

void *
__wrap_malloc(size_t size)
{
	if (wrap_malloc_fail) {
		wrap_malloc_fail = 0;
		errno = ENOMEM;
		return NULL;
	}
	return __real_malloc(size);
}

int
__wrap_regcomp(regex_t *preg, const char *pattern, int cflags)
{
	if (wrap_regcomp_fail) {
		wrap_regcomp_fail = 0;
		return REG_BADPAT;
	}
	return __real_regcomp(preg, pattern, cflags);
}

ssize_t
__wrap_read(int fd, void *buf, size_t len)
{
	if (inject_read_eintr) {
		inject_read_eintr = 0;
		errno = EINTR;
		return -1;
	}
	if (inject_read_err) {
		inject_read_err = 0;
		errno = EIO;
		return -1;
	}
	return __real_read(fd, buf, len);
}

ssize_t
__wrap_pread(int fd, void *buf, size_t len, off_t off)
{
	if (inject_pread_eintr) {
		inject_pread_eintr = 0;
		errno = EINTR;
		return -1;
	}
	return __real_pread(fd, buf, len, off);
}

ssize_t
__wrap_write(int fd, const void *buf, size_t len)
{
	if (inject_write_mode) {
		int mode = inject_write_mode;
		inject_write_mode = 0;
		if (mode == 1) { errno = EINTR; return -1; }
		if (mode == 3) return __real_write(fd, buf, len > 1 ? len / 2 : len);
		return 0;
	}
	return __real_write(fd, buf, len);
}

ssize_t
__wrap_pwrite(int fd, const void *buf, size_t len, off_t off)
{
	if (inject_pwrite_mode) {
		int mode = inject_pwrite_mode;
		inject_pwrite_mode = 0;
		if (mode == 1) { errno = EINTR; return -1; }
		if (mode == 3) return __real_pwrite(fd, buf, len > 1 ? len / 2 : len, off);
		if (mode == 4) { errno = EIO; return -1; }
		return 0;
	}
	return __real_pwrite(fd, buf, len, off);
}

#ifdef CFAN_TEST_WITH_CFAN
#define CFAN_TEST_NTEMPS LEN(c_table_temps)
#define CFAN_TEST_NFANS LEN(c_table_fans)
#else
#define CFAN_TEST_NTEMPS 2
#define CFAN_TEST_NFANS 5
#endif

static char temp_paths[CFAN_TEST_NTEMPS][256];
static char fan_paths[CFAN_TEST_NFANS][256];
static char fan_enable_paths[CFAN_TEST_NFANS][256];
static char sysfs_like_path[256];
static char sysfs_resolved_path[256];
static int fixture_lock_fd = -1;

static TEST_UNUSED void
clear_wrappers(void)
{
	wrap_access_fail_path = NULL;
	wrap_access_errno = ENOENT;
	wrap_glob_mode = 0;
	wrap_glob_result = NULL;
	wrap_open_fail_path = NULL;
	wrap_open_fail_left = 0;
	wrap_open_errno = ENOENT;
	wrap_open_log_fd = -1;
	wrap_open_hook = NULL;
	wrap_signal_fail_at = 0;
	wrap_signal_errno = EINVAL;
	wrap_nanosleep_mode = 0;
	wrap_nanosleep_hook = NULL;
	wrap_calloc_fail = 0;
	wrap_close_fail_left = 0;
	wrap_mkdir_fail = 0;
	wrap_chmod_fail_path = NULL;
	wrap_fchmod_fail = 0;
	wrap_malloc_fail = 0;
	wrap_regcomp_fail = 0;
	inject_read_eintr = 0;
	inject_read_err = 0;
	inject_pread_eintr = 0;
	inject_write_mode = 0;
	inject_pwrite_mode = 0;
}

#ifdef CFAN_COVERAGE
extern void __gcov_dump(void);

static void
coverage_dump_on_abort(int sig)
{
	__gcov_dump();
	(void)signal(sig, SIG_DFL);
	(void)raise(sig);
}
#endif

static TEST_UNUSED void
unlink_if_possible(const char *path)
{
	(void)unlink(path);
}

static TEST_UNUSED void
remove_runtime(void)
{
	unlink_if_possible(CFAN_PATH "/" CFAN_FILE_CURVE);
	unlink_if_possible(CFAN_PATH "/" CFAN_FILE_LOCK);
#if CFAN_TEMP_CPU_BFS
	unlink_if_possible(CFAN_CPU_BFS_PATH);
#endif
	(void)rmdir(CFAN_PATH);
}

static TEST_UNUSED void
ensure_runtime(void)
{
	(void)mkdir(CFAN_PATH, 0777);
}

static TEST_UNUSED void
write_file(const char *path, const char *data, size_t len)
{
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd == -1) { fail("fixture open"); return; }
	if (write(fd, data, len) != (ssize_t)len) fail("fixture write");
	close(fd);
}

static TEST_UNUSED void
fixture_lock(void)
{
	if (fixture_lock_fd != -1)
		return;
	fixture_lock_fd = open("/tmp/opencode/cfan-test.lock", O_CREAT | O_RDWR, 0666);
	if (fixture_lock_fd == -1) { fail("fixture lock open"); return; }
	if (flock(fixture_lock_fd, LOCK_EX) == -1) {
		fail("fixture lock");
		close(fixture_lock_fd);
		fixture_lock_fd = -1;
	}
}

static TEST_UNUSED void
fixture_reset(void)
{
	unsigned int i;

	clear_wrappers();
#ifdef CFAN_TEST_WITH_CFAN
#	if CFAN_TEMP_CPU_BFS
	bfs_writer_close(&c_cpu_bfs_writer);
#	endif
#endif
#ifdef CFAN_COVERAGE
	(void)signal(SIGABRT, coverage_dump_on_abort);
#endif
	remove_runtime();
	(void)mkdir("/tmp/opencode", 0777);
	fixture_lock();
	(void)mkdir("/tmp/opencode/cfan-fixture", 0777);
	(void)mkdir("/tmp/opencode/cfan-fixture/sys", 0777);
	(void)mkdir("/tmp/opencode/cfan-fixture/sys/devices", 0777);
	(void)mkdir("/tmp/opencode/cfan-fixture/sys/devices/platform", 0777);
	(void)mkdir("/tmp/opencode/cfan-fixture/sys/devices/platform/fake.0", 0777);
	(void)mkdir("/tmp/opencode/cfan-fixture/sys/devices/platform/fake.0/hwmon", 0777);
	(void)mkdir("/tmp/opencode/cfan-fixture/sys/devices/platform/fake.0/hwmon/hwmon7", 0777);
	for (i = 0; i < CFAN_TEST_NTEMPS; ++i) {
		snprintf(temp_paths[i], sizeof(temp_paths[i]), "/tmp/opencode/cfan-fixture/temp%u", i);
		unlink_if_possible(temp_paths[i]);
		write_file(temp_paths[i], "55000\n", 6);
	}
	for (i = 0; i < CFAN_TEST_NFANS; ++i) {
		snprintf(fan_paths[i], sizeof(fan_paths[i]), "/tmp/opencode/cfan-fixture/pwm%u", i);
		snprintf(fan_enable_paths[i], sizeof(fan_enable_paths[i]),
		         "/tmp/opencode/cfan-fixture/pwm%u_enable", i);
		unlink_if_possible(fan_paths[i]);
		unlink_if_possible(fan_enable_paths[i]);
		write_file(fan_paths[i], "51\n", 3);
		write_file(fan_enable_paths[i], "2\n", 2);
	}
	snprintf(sysfs_like_path, sizeof(sysfs_like_path),
	         "/tmp/opencode/cfan-fixture/sys/devices/platform/fake.0/hwmon/hwmon7/temp1_input");
	snprintf(sysfs_resolved_path, sizeof(sysfs_resolved_path),
	         "/tmp/opencode/cfan-fixture/sys/devices/platform/fake.0/hwmon/hwmon7/temp2_input");
	unlink_if_possible(sysfs_like_path);
	unlink_if_possible(sysfs_resolved_path);
	write_file(sysfs_like_path, "55000\n", 6);
	write_file(sysfs_resolved_path, "72000\n", 6);
#if CFAN_TEMP_GPU_BFS
	unlink_if_possible(CFAN_GPU_BFS_PATH);
#endif
	unlink_if_possible(CFAN_GPU_TEMP_FILE);
#ifdef CFAN_TEST_WITH_CFAN
	wrap_nanosleep_flag = &c_sig_caught;
	fake_nvml_reset();
	free(nv_device);
	nv_device = NULL;
	nv_inited = 0;
	nv_device_count = 0;
	nv_ret = NVML_SUCCESS;
	nv_init();
	for (i = 0; i < CFAN_TEST_NTEMPS; ++i) {
		c_table_temps[i] = temp_paths[i];
		c_temp_fds[i] = -1;
	}
	for (i = 0; i < CFAN_TEST_NFANS; ++i) {
		c_table_fans[i] = fan_paths[i];
		c_table_fans_enable[i] = fan_enable_paths[i];
		c_fan_fds[i] = -1;
	}
	c_sig_caught = 0;
	c_table_fn_temps[0] = c_temp_sysfs_max_get;
#if CFAN_TEMP_GPU_BFS
	c_table_fn_temps[1] = c_temp_gpu_bfs_get;
	bfs_reader_close(&c_gpu_bfs_reader);
	{
		/* c_gpu_bfs_init waits up to 10 attempts for nvspeed;
		 * do not really sleep in tests. */
		int saved_mode = wrap_nanosleep_mode;
		wrap_nanosleep_mode = 1;
		c_gpu_bfs_init();
		wrap_nanosleep_mode = saved_mode;
	}
#else
	c_table_fn_temps[1] = nv_temp_gpu_get_max;
#endif
#	if CFAN_TEMP_CPU_BFS
	c_cpu_bfs_init();
#	endif
	temptospeed = FAN_CURVE_DEFAULT;
#endif
}

#if defined(CFAN_TEST_WITH_CFAN) && (CFAN_TEMP_GPU_BFS || CFAN_TEMP_CPU_BFS)
static TEST_UNUSED void
bfs_counter_set(const char *path, int64_t value)
{
	bfs_writer_ty writer = {0};
	if (bfs_writer_open(&writer, path) != 0) {
		fail("bfs writer open");
		return;
	}
	if (bfs_write(&writer, value) != 0)
		fail("bfs writer write");
	bfs_writer_close(&writer);
}

static TEST_UNUSED void
bfs_counter_poke(const char *path, uint32_t value)
{
	bfs_writer_ty writer = {0};
	if (bfs_writer_open(&writer, path) != 0) {
		fail("bfs poke open");
		return;
	}
	if (bfs_write(&writer, 0) != 0) {
		fail("bfs poke init");
		bfs_writer_close(&writer);
		return;
	}
	uint64_t packed = bfs_internal_from_file(
	    atomic_load_explicit(&writer.map.m->packed, memory_order_acquire));
	uint32_t seq = bfs_internal_seq_version_next(
	    bfs_internal_pack_seq(packed));
	uint64_t poked = bfs_internal_to_file(bfs_internal_pack(seq, value));
	atomic_store_explicit(&writer.map.m->packed, poked,
	                      memory_order_release);
	bfs_writer_close(&writer);
}
#endif

static TEST_UNUSED int
read_file(const char *path, char *buf, size_t cap)
{
	int fd = open(path, O_RDONLY);
	if (fd == -1) return -1;
	ssize_t n = read(fd, buf, cap - 1);
	close(fd);
	if (n < 0) return -1;
	buf[n] = '\0';
	return (int)n;
}

static TEST_UNUSED int
run_child(void (*fn)(void))
{
	pid_t pid = fork();
	if (pid == -1) { fail("fork"); return 0; }
	if (pid == 0) {
		fn();
#ifdef CFAN_COVERAGE
		exit(0);
#else
		_exit(0);
#endif
	}
	int status = 0;
	(void)waitpid(pid, &status, 0);
	return status;
}

#define EXPECT_ABORT(status, msg) CHECK(WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT, msg)
#define EXPECT_EXIT(status, code, msg) CHECK(WIFEXITED(status) && WEXITSTATUS(status) == (code), msg)

static TEST_UNUSED char *
capture_output(void (*fn)(void), size_t *out_len)
{
	int p[2];
	if (pipe(p) == -1) { fail("pipe"); return NULL; }
	int saved = dup(STDOUT_FILENO);
	(void)fflush(stdout);
	(void)dup2(p[1], STDOUT_FILENO);
	close(p[1]);
	fn();
	(void)fflush(stdout);
	(void)dup2(saved, STDOUT_FILENO);
	close(saved);
	char *buf = malloc(65536);
	if (buf == NULL) { close(p[0]); fail("malloc"); return NULL; }
	size_t total = 0;
	for (;;) {
		ssize_t n = read(p[0], buf + total, 65535 - total);
		if (n <= 0 || total >= 65535) break;
		total += (size_t)n;
	}
	buf[total] = '\0';
	close(p[0]);
	*out_len = total;
	return buf;
}

static TEST_UNUSED int
capture_child(void (*fn)(void), int which, char **out, size_t *out_len)
{
	int p[2];
	if (pipe(p) == -1) { fail("pipe"); return 0; }
	pid_t pid = fork();
	if (pid == -1) { fail("fork"); close(p[0]); close(p[1]); return 0; }
	if (pid == 0) {
		close(p[0]);
		(void)dup2(p[1], which);
		close(p[1]);
		fn();
		(void)fflush(stdout);
		(void)fflush(stderr);
#ifdef CFAN_COVERAGE
		exit(0);
#else
		_exit(0);
#endif
	}
	close(p[1]);
	char *buf = malloc(65536);
	if (buf == NULL) { close(p[0]); fail("malloc"); return 0; }
	size_t total = 0;
	for (;;) {
		ssize_t n = read(p[0], buf + total, 65535 - total);
		if (n <= 0 || total >= 65535) break;
		total += (size_t)n;
	}
	buf[total] = '\0';
	close(p[0]);
	int status = 0;
	(void)waitpid(pid, &status, 0);
	*out = buf;
	*out_len = total;
	return status;
}

#endif /* CFAN_TEST_HARNESS_H */
