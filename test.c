#include "config.h"
#include "util.h"
#include "step.h"
#include "temp.h"
#include "cfan.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdarg.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/resource.h>
#include <glob.h>

#define main cfan_main
#include "cfan.c"
#undef main
#define main cfan_print_main
#include "cfan-print.c"
#undef main
#include "curve.c"

static unsigned int tests_run;
static unsigned int tests_failed;

#define TEST(name)                                                          \
	do {                                                                \
		++tests_run;                                                \
		name();                                                         \
		printf("  PASS %s\n", #name);                                   \
	} while (0)

#define CHECK(cond, msg) do { if (!(cond)) fail(msg); } while (0)

static void
fail(const char *msg)
{
	fprintf(stderr, "  FAIL %s\n", msg); fprintf(stderr,"FAIL_MSG:%s\n",msg);
	++tests_failed;
}

/* Test-local syscall interposition. Wrappers default to the real call. */
extern int __real_access(const char *, int);
extern int __real_glob(const char *, int, int (*)(const char *, int), glob_t *);
extern int __real_open(const char *, int, ...);
extern int __real_nanosleep(const struct timespec *, struct timespec *);
extern void *__real_calloc(size_t, size_t);

typedef void (*test_sighandler)(int);
extern test_sighandler __real_signal(int, test_sighandler);
extern ssize_t __real_read(int, void *, size_t);
extern ssize_t __real_pread(int, void *, size_t, off_t);
extern ssize_t __real_write(int, const void *, size_t);
extern ssize_t __real_pwrite(int, const void *, size_t, off_t);

static const char *wrap_access_fail_path;
static int wrap_glob_mode;
static const char *wrap_glob_result;
static const char *wrap_open_fail_path;
static int wrap_open_fail_left;
static int wrap_open_log_fd = -1;
static int child_log_fd = -1;
static int wrap_signal_fail_at;
static int wrap_nanosleep_mode;
static int wrap_calloc_fail;
static int inject_read_eintr;
static int inject_pread_eintr;
static int inject_write_mode;
static int inject_pwrite_mode;

int
__wrap_access(const char *path, int mode)
{
	if (wrap_access_fail_path && !strcmp(path, wrap_access_fail_path)) {
		errno = ENOENT;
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
		pglob->gl_pathv = malloc(2 * sizeof(char *));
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
			errno = ENOENT;
			return -1;
		}
	}
	return __real_open(path, flags, mode);
}

test_sighandler
__wrap_signal(int sig, test_sighandler handler)
{
	if (wrap_signal_fail_at > 0 && --wrap_signal_fail_at == 0) {
		errno = EINVAL;
		return SIG_ERR;
	}
	return __real_signal(sig, handler);
}

int
__wrap_nanosleep(const struct timespec *req, struct timespec *rem)
{
	if (wrap_nanosleep_mode) {
		if (wrap_nanosleep_mode == 2)
			c_sig_caught = 1;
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

ssize_t
__wrap_read(int fd, void *buf, size_t len)
{
	if (inject_read_eintr) {
		inject_read_eintr = 0;
		errno = EINTR;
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
		return 0;
	}
	return __real_pwrite(fd, buf, len, off);
}

static char temp_paths[LEN(c_table_temps)][256];
static char fan_paths[LEN(c_table_fans)][256];
static char fan_enable_paths[LEN(c_table_fans_enable)][256];
static char sysfs_like_path[256];
static char sysfs_resolved_path[256];

static void
clear_wrappers(void)
{
	wrap_access_fail_path = NULL;
	wrap_glob_mode = 0;
	wrap_glob_result = NULL;
	wrap_open_fail_path = NULL;
	wrap_open_fail_left = 0;
	wrap_open_log_fd = -1;
	wrap_signal_fail_at = 0;
	wrap_nanosleep_mode = 0;
	wrap_calloc_fail = 0;
	inject_read_eintr = 0;
	inject_pread_eintr = 0;
	inject_write_mode = 0;
	inject_pwrite_mode = 0;
}

static void
unlink_if_possible(const char *path)
{
	(void)unlink(path);
}

static void
remove_runtime(void)
{
	unlink_if_possible(CFAN_PATH "/" CFAN_FILE_CURVE);
	unlink_if_possible(CFAN_PATH "/" CFAN_FILE_LOCK);
	unlink_if_possible(CFAN_PATH "/" CFAN_FILE_TEMP_CPU);
	(void)rmdir(CFAN_PATH);
}

static void
ensure_runtime(void)
{
	(void)mkdir(CFAN_PATH, 0777);
}

static void
write_file(const char *path, const char *data, size_t len)
{
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd == -1) { fail("fixture open"); return; }
	if (write(fd, data, len) != (ssize_t)len) fail("fixture write");
	close(fd);
}

static void
fixture_reset(void)
{
	clear_wrappers();
	fake_nvml_reset();
	free(nv_device);
	nv_device = NULL;
	nv_inited = 0;
	nv_device_count = 0;
	nv_ret = NVML_SUCCESS;
	nv_init();
	remove_runtime();
	(void)mkdir("/tmp/opencode", 0777);
	(void)mkdir("/tmp/opencode/cfan-fixture", 0777);
	(void)mkdir("/tmp/opencode/cfan-fixture/sys", 0777);
	(void)mkdir("/tmp/opencode/cfan-fixture/sys/devices", 0777);
	(void)mkdir("/tmp/opencode/cfan-fixture/sys/devices/platform", 0777);
	(void)mkdir("/tmp/opencode/cfan-fixture/sys/devices/platform/fake.0", 0777);
	(void)mkdir("/tmp/opencode/cfan-fixture/sys/devices/platform/fake.0/hwmon", 0777);
	(void)mkdir("/tmp/opencode/cfan-fixture/sys/devices/platform/fake.0/hwmon/hwmon7", 0777);
	for (unsigned int i = 0; i < LEN(c_table_temps); ++i) {
		snprintf(temp_paths[i], sizeof(temp_paths[i]), "/tmp/opencode/cfan-fixture/temp%u", i);
		c_table_temps[i] = temp_paths[i];
		c_temp_fds[i] = -1;
		unlink_if_possible(temp_paths[i]);
		write_file(temp_paths[i], "55000\n", 6);
	}
	for (unsigned int i = 0; i < LEN(c_table_fans); ++i) {
		snprintf(fan_paths[i], sizeof(fan_paths[i]), "/tmp/opencode/cfan-fixture/pwm%u", i);
		snprintf(fan_enable_paths[i], sizeof(fan_enable_paths[i]), "/tmp/opencode/cfan-fixture/pwm%u_enable", i);
		c_table_fans[i] = fan_paths[i];
		c_table_fans_enable[i] = fan_enable_paths[i];
		c_fan_fds[i] = -1;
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
	c_sig_caught = 0;
	c_table_fn_temps[0] = c_temp_sysfs_max_get;
	c_table_fn_temps[1] = nv_temp_gpu_get_max;
	temptospeed = FAN_CURVE_DEFAULT;
	global_fd_temp_cpu = -1;
	global_temp_cpu_old_sz = 0;
	global_temp_cpu_max = 0;
}

static int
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

static int
run_child(void (*fn)(void))
{
	pid_t pid = fork();
	if (pid == -1) { fail("fork"); return 0; }
	if (pid == 0) {
		fn();
		_exit(0);
	}
	int status = 0;
	(void)waitpid(pid, &status, 0);
	return status;
}

#define EXPECT_ABORT(status, msg) CHECK(WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT, msg)
#define EXPECT_EXIT(status, code, msg) CHECK(WIFEXITED(status) && WEXITSTATUS(status) == (code), msg)

static char *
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

static int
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
		_exit(0);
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

static void
test_atou_le3_1digit(void)
{
	if (c_atou_le3("0", 1) != 0) fail("atou0");
	if (c_atou_le3("5", 1) != 5) fail("5");
	if (c_atou_le3("9", 1) != 9) fail("9");
}

static void
test_atou_le3_2digit(void)
{
	if (c_atou_le3("10", 2) != 10) fail("10");
	if (c_atou_le3("51", 2) != 51) fail("51");
	if (c_atou_le3("99", 2) != 99) fail("99");
}

static void
test_atou_le3_3digit(void)
{
	if (c_atou_le3("100", 3) != 100) fail("100");
	if (c_atou_le3("200", 3) != 200) fail("200");
	if (c_atou_le3("255", 3) != 255) fail("255");
}

static void
test_utoa_le3_1digit(void)
{
	/* spec_c_utoa_le3_p */
	char buf[4] = {0}, buf2[4] = {0}, buf3[4] = {0};
	if (c_utoa_le3_p(0, buf) != buf + 1 || strcmp(buf, "0") != 0) fail("utoa0");
	if (c_utoa_le3_p(5, buf2) != buf2 + 1 || strcmp(buf2, "5") != 0) fail("5");
	if (c_utoa_le3_p(9, buf3) != buf3 + 1 || strcmp(buf3, "9") != 0) fail("9");
}

static void
test_utoa_le3_2digit(void)
{
	char buf[4] = {0}, buf2[4] = {0}, buf3[4] = {0};
	if (c_utoa_le3_p(10, buf) != buf + 2 || strcmp(buf, "10") != 0) fail("10");
	if (c_utoa_le3_p(51, buf2) != buf2 + 2 || strcmp(buf2, "51") != 0) fail("51");
	if (c_utoa_le3_p(99, buf3) != buf3 + 2 || strcmp(buf3, "99") != 0) fail("99");
}

static void
test_utoa_le3_3digit(void)
{
	char buf[4] = {0}, buf2[4] = {0}, buf3[4] = {0};
	if (c_utoa_le3_p(100, buf) != buf + 3 || strcmp(buf, "100") != 0) fail("100");
	if (c_utoa_le3_p(200, buf2) != buf2 + 3 || strcmp(buf2, "200") != 0) fail("200");
	if (c_utoa_le3_p(255, buf3) != buf3 + 3 || strcmp(buf3, "255") != 0) fail("255");
}

static void
test_temp_fd_get_basic(void)
{
	FILE *f = tmpfile();
	if (!f) { fail("tmpfile"); return; }
	fwrite("55000\n", 1, 6, f); fflush(f);
	unsigned int result = c_temp_fd_get(fileno(f));
	fclose(f);
	if (result != 55) fail("55000 -> 55");
}

static void
test_temp_fd_get_nonl(void)
{
	FILE *f = tmpfile();
	if (!f) { fail("tmpfile"); return; }
	fwrite("55000", 1, 5, f); fflush(f);
	unsigned int result = c_temp_fd_get(fileno(f));
	fclose(f);
	if (result != 55) fail("55000 no newline -> 55");
}

static void
test_temp_fd_get_hundred(void)
{
	FILE *f = tmpfile();
	if (!f) { fail("tmpfile"); return; }
	fwrite("100000\n", 1, 7, f); fflush(f);
	unsigned int result = c_temp_fd_get(fileno(f));
	fclose(f);
	if (result != 100) fail("100000 -> 100");
}

static void
test_temp_fd_get_zero(void)
{
	FILE *f = tmpfile();
	if (!f) { fail("tmpfile"); return; }
	fwrite("00000\n", 1, 6, f); fflush(f);
	unsigned int result = c_temp_fd_get(fileno(f));
	fclose(f);
	if (result != 0) fail("00000 -> 0");
}

static void
test_temp_fd_get_err(void)
{
	if (c_temp_fd_get(-1) != (unsigned int)-1) fail("bad fd -> -1");
}

static void
test_step_get_spike(void)
{
	unsigned int curr = 100, last = 50;
	unsigned int hot = c_step_get(&curr, last, 60, 0);
	if (curr != 54 || hot != 1) fail("spike");
}

static void
test_step_get_hot_exceeded(void)
{
	unsigned int curr = 100, last = 50;
	unsigned int hot = c_step_get(&curr, last, 60, SPIKE_MAX + 1);
	if (curr != 100 || hot != 0) fail("hot exceeded");
}

static void
test_step_get_hightemp(void)
{
	unsigned int curr = 100, last = 50;
	unsigned int hot = c_step_get(&curr, last, SPIKE_TEMP_MAX, 0);
	if (curr != 100 || hot != 0) fail("hightemp");
}

static void
test_step_get_small_rise(void)
{
	unsigned int curr = 55, last = 50;
	unsigned int hot = c_step_get(&curr, last, 60, 0);
	if (curr != 55 || hot != 0) fail("small rise");
}

static void
test_step_get_rampdown_sharp(void)
{
	unsigned int curr = 30, last = 50;
	unsigned int hot = c_step_get(&curr, last, 60, 0);
	if (curr != 42 || hot != 0) fail("sharp down");
}

static void
test_step_get_rampdown_gentle(void)
{
	unsigned int curr = 44, last = 50;
	unsigned int hot = c_step_get(&curr, last, 60, 0);
	if (curr != 44 || hot != 0) fail("gentle down");
}

static void
test_step_get_rampdown_boundary(void)
{
	unsigned int curr = 42, last = 50;
	unsigned int hot = c_step_get(&curr, last, 60, 0);
	if (curr != 42 || hot != 0) fail("down boundary");
}

#define IO_BIG (256 * 1024)

static void
test_read_line_basic(void)
{
	FILE *f = tmpfile();
	if (!f) { fail("tmpfile"); return; }
	fwrite("55000\n", 1, 6, f); fflush(f); rewind(f);
	char buf[16];
	ssize_t n = c_read_line(fileno(f), buf, sizeof(buf));
	fclose(f);
	if (n != 5 || strcmp(buf, "55000") != 0) fail("read line basic");
}

static void
test_read_line_no_newline(void)
{
	FILE *f = tmpfile();
	if (!f) { fail("tmpfile"); return; }
	fwrite("55000", 1, 5, f); fflush(f); rewind(f);
	char buf[16];
	ssize_t n = c_read_line(fileno(f), buf, sizeof(buf));
	fclose(f);
	if (n != 5 || strcmp(buf, "55000") != 0) fail("read line no newline");
}

static void
test_read_line_empty(void)
{
	FILE *f = tmpfile();
	if (!f) { fail("tmpfile"); return; }
	char buf[16] = "x";
	ssize_t n = c_read_line(fileno(f), buf, sizeof(buf));
	fclose(f);
	if (n != 0 || buf[0] != '\0') fail("read line empty");
}

static void
test_read_line_bad_fd(void)
{
	char buf[16];
	if (c_read_line(-1, buf, sizeof(buf)) != -1) fail("read line bad fd");
}

static void
test_read_line_partial(void)
{
	int sv[2];
	if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == -1) { fail("socketpair"); return; }
	pid_t pid = fork();
	if (pid == -1) { fail("fork"); close(sv[0]); close(sv[1]); return; }
	if (pid == 0) {
		close(sv[0]);
		const struct timespec ts = {0, 20000000L};
		(void)write(sv[1], "55", 2);
		nanosleep(&ts, NULL);
		(void)write(sv[1], "000\n", 4);
		close(sv[1]);
		_exit(0);
	}
	close(sv[1]);
	const struct timespec ts = {0, 5000000L};
	nanosleep(&ts, NULL);
	char buf[16];
	ssize_t n = c_read_line(sv[0], buf, sizeof(buf));
	close(sv[0]);
	int status;
	(void)waitpid(pid, &status, 0);
	if (n != 5 || strcmp(buf, "55000") != 0) fail("read line partial");
}

static void
test_read_line_at_rewind(void)
{
	FILE *f = tmpfile();
	if (!f) { fail("tmpfile"); return; }
	fwrite("55000\n", 1, 6, f); fflush(f);
	char b1[16], b2[16];
	ssize_t n1 = c_read_line_at(fileno(f), b1, sizeof(b1), 0);
	ssize_t n2 = c_read_line_at(fileno(f), b2, sizeof(b2), 0);
	fclose(f);
	if (n1 != 5 || n2 != 5 || strcmp(b1, "55000") != 0 || strcmp(b2, "55000") != 0)
		fail("read line at rewind");
}

static void
test_write_full_big(void)
{
	FILE *f = tmpfile();
	if (!f) { fail("tmpfile"); return; }
	char *big = malloc(IO_BIG);
	if (!big) { fclose(f); fail("malloc"); return; }
	memset(big, 'A', IO_BIG);
	ssize_t n = c_write_full(fileno(f), big, IO_BIG);
	off_t sz = lseek(fileno(f), 0, SEEK_END);
	free(big);
	fclose(f);
	if (n != (ssize_t)IO_BIG || sz != (off_t)IO_BIG) fail("write full big");
}

static void
test_write_full_partial(void)
{
	int sv[2];
	if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == -1) { fail("socketpair"); return; }
	int sndbuf = 4096;
	(void)setsockopt(sv[0], SOL_SOCKET, SO_SNDBUF, &sndbuf, sizeof(sndbuf));
	pid_t pid = fork();
	if (pid == -1) { fail("fork"); close(sv[0]); close(sv[1]); return; }
	if (pid == 0) {
		close(sv[0]);
		size_t total = 0;
		char rbuf[1024];
		while (total < IO_BIG) {
			ssize_t n = read(sv[1], rbuf, sizeof(rbuf));
			if (n <= 0) break;
			total += (size_t)n;
		}
		close(sv[1]);
		_exit(total == IO_BIG ? 0 : 1);
	}
	close(sv[1]);
	char *big = malloc(IO_BIG);
	if (!big) { close(sv[0]); (void)waitpid(pid, NULL, 0); fail("malloc"); return; }
	memset(big, 'B', IO_BIG);
	ssize_t n = c_write_full(sv[0], big, IO_BIG);
	close(sv[0]);
	free(big);
	int status = 0;
	(void)waitpid(pid, &status, 0);
	if (n != (ssize_t)IO_BIG || !WIFEXITED(status) || WEXITSTATUS(status) != 0)
		fail("write full partial");
}

static void
test_write_full_bad_fd(void)
{
	if (c_write_full(-1, "x", 1) != -1) fail("write full bad fd");
}

static void
test_pwrite_full(void)
{
	FILE *f = tmpfile();
	if (!f) { fail("tmpfile"); return; }
	const char src[] = "1234567";
	ssize_t n = c_pwrite_full(fileno(f), src, sizeof(src) - 1, 0);
	off_t sz = lseek(fileno(f), 0, SEEK_END);
	char dst[sizeof(src)] = "";
	ssize_t rn = pread(fileno(f), dst, sizeof(src) - 1, 0);
	fclose(f);
	if (n != (ssize_t)(sizeof(src) - 1) || sz != (off_t)(sizeof(src) - 1)
	    || rn != (ssize_t)(sizeof(src) - 1) || strcmp(dst, src) != 0)
		fail("pwrite full");
}

static void
test_pwrite_full_bad_fd(void)
{
	if (c_pwrite_full(-1, "x", 1, 0) != -1) fail("pwrite full bad fd");
}

static void
test_temp_fd_get_short_data(void)
{
	FILE *f = tmpfile();
	if (!f) { fail("tmpfile"); return; }
	fwrite("55", 1, 2, f); fflush(f);
	if (c_temp_fd_get(fileno(f)) != (unsigned int)-1) fail("short temp data -> -1");
	fclose(f);
}

static void
test_temp_fd_get_empty(void)
{
	FILE *f = tmpfile();
	if (!f) { fail("tmpfile"); return; }
	if (c_temp_fd_get(fileno(f)) != (unsigned int)-1) fail("empty temp file -> -1");
	fclose(f);
}

static void
test_atou_le3_edge_bounds(void)
{
	if (c_atou_le3("000", 3) != 0 || c_atou_le3("999", 3) != 999) fail("atou bounds");
}

static void
test_utoa_le3_edge_bounds(void)
{
	char b[4] = {0};
	char *e = c_utoa_le3_p(0, b);
	if (e != b + 1 || b[0] != '0') fail("edge0");
	e = c_utoa_le3_p(999, b);
	if (e != b + 3 || memcmp(b, "999", 3) != 0) fail("999");
}

static void
test_read_line_at_negative_bad_fd(void)
{
	char b[8];
	if (c_read_line_at(-1, b, sizeof b, 0) != -1) fail("read line at bad fd");
}

static void
test_pwrite_full_edge_zero(void)
{
	int fd = open("/dev/null", O_WRONLY);
	if (fd < 0) { fail("open"); return; }
	if (c_pwrite_full(fd, "", 0, 0) != 0) fail("pwrite zero");
	close(fd);
}

static void
test_step_get_edge_equal(void)
{
	unsigned int curr = 50, last = 50;
	unsigned int hot = c_step_get(&curr, last, 60, 0);
	if (curr != 50 || hot != 0) fail("equal");
}

static void
test_read_line_cap_zero(void)
{
	int fd = open(temp_paths[0], O_RDONLY);
	if (fd == -1) { fail("open"); return; }
	char buf[8] = "x";
	CHECK(c_read_line(fd, buf, 0) == -1, "read line cap 0");
	CHECK(buf[0] == 'x', "read line cap 0 must not write");
	close(fd);
}

static void
test_read_line_cap_one(void)
{
	int fd = open(temp_paths[0], O_RDONLY);
	if (fd == -1) { fail("open"); return; }
	char buf[8];
	CHECK(c_read_line(fd, buf, 1) == 0 && buf[0] == '\0', "read line cap 1");
	close(fd);
}

static void
test_read_line_eintr(void)
{
	int fd = open(temp_paths[0], O_RDONLY);
	if (fd == -1) { fail("open"); return; }
	char buf[16];
	inject_read_eintr = 1;
	ssize_t n = c_read_line(fd, buf, sizeof(buf));
	inject_read_eintr = 0;
	CHECK(n == 5 && !strcmp(buf, "55000"), "read line EINTR retry");
	close(fd);
}

static void
test_read_line_at_cap_zero(void)
{
	int fd = open(temp_paths[0], O_RDONLY);
	if (fd == -1) { fail("open"); return; }
	char buf[8];
	CHECK(c_read_line_at(fd, buf, 0, 0) == -1, "read line at cap 0");
	close(fd);
}

static void
test_read_line_at_offset_unchanged(void)
{
	int fd = open(temp_paths[0], O_RDONLY);
	if (fd == -1) { fail("open"); return; }
	CHECK(lseek(fd, 3, SEEK_SET) == 3, "lseek setup");
	char buf[16];
	CHECK(c_read_line_at(fd, buf, sizeof(buf), 0) == 5, "read line at content");
	CHECK(lseek(fd, 0, SEEK_CUR) == 3, "read line at offset unchanged");
	close(fd);
}

static void
test_read_line_at_eintr(void)
{
	int fd = open(temp_paths[0], O_RDONLY);
	if (fd == -1) { fail("open"); return; }
	char buf[16];
	inject_pread_eintr = 1;
	ssize_t n = c_read_line_at(fd, buf, sizeof(buf), 0);
	inject_pread_eintr = 0;
	CHECK(n == 5 && !strcmp(buf, "55000"), "read line at EINTR retry");
	close(fd);
}

static void
test_write_full_zero(void)
{
	int fd = open(fan_paths[0], O_WRONLY);
	if (fd == -1) { fail("open"); return; }
	CHECK(c_write_full(fd, "", 0) == 0, "write full zero length");
	close(fd);
}

static void
test_write_full_eintr(void)
{
	int fd = open(fan_paths[0], O_WRONLY | O_TRUNC);
	if (fd == -1) { fail("open"); return; }
	inject_write_mode = 1;
	ssize_t n = c_write_full(fd, "123\n", 4);
	inject_write_mode = 0;
	CHECK(n == 4, "write full EINTR retry return");
	char buf[16];
	CHECK(read_file(fan_paths[0], buf, sizeof(buf)) == 4 && !strcmp(buf, "123\n"),
	      "write full EINTR retry content");
	close(fd);
}

static void
test_write_full_zero_return(void)
{
	int fd = open(fan_paths[0], O_WRONLY | O_TRUNC);
	if (fd == -1) { fail("open"); return; }
	inject_write_mode = 2;
	ssize_t n = c_write_full(fd, "123\n", 4);
	inject_write_mode = 0;
	CHECK(n == -1, "write returning 0 must fail without looping");
	close(fd);
}

static void
test_pwrite_full_offset_unchanged(void)
{
	int fd = open(fan_paths[0], O_RDWR | O_TRUNC);
	if (fd == -1) { fail("open"); return; }
	CHECK(lseek(fd, 5, SEEK_SET) == 5, "lseek setup");
	ssize_t n = c_pwrite_full(fd, "77\n", 3, 0);
	CHECK(n == 3 && lseek(fd, 0, SEEK_CUR) == 5, "pwrite full offset unchanged");
	char buf[16];
	CHECK(read_file(fan_paths[0], buf, sizeof(buf)) == 3 && !strcmp(buf, "77\n"),
	      "pwrite full offset content");
	close(fd);
}

static void
test_pwrite_full_eintr(void)
{
	int fd = open(fan_paths[0], O_RDWR | O_TRUNC);
	if (fd == -1) { fail("open"); return; }
	inject_pwrite_mode = 1;
	ssize_t n = c_pwrite_full(fd, "88\n", 3, 0);
	inject_pwrite_mode = 0;
	CHECK(n == 3, "pwrite full EINTR retry return");
	char buf[16];
	CHECK(read_file(fan_paths[0], buf, sizeof(buf)) == 3 && !strcmp(buf, "88\n"),
	      "pwrite full EINTR retry content");
	close(fd);
}

static void
test_pwrite_full_zero_return(void)
{
	int fd = open(fan_paths[0], O_RDWR | O_TRUNC);
	if (fd == -1) { fail("open"); return; }
	inject_pwrite_mode = 2;
	ssize_t n = c_pwrite_full(fd, "99\n", 3, 0);
	inject_pwrite_mode = 0;
	CHECK(n == -1, "pwrite returning 0 must fail");
	close(fd);
}

static void
test_step_get_equal_nonzero_hot(void)
{
	unsigned int curr = 50;
	unsigned int hot = c_step_get(&curr, 50, 60, 5);
	CHECK(curr == 50 && hot == 0, "equal speed with nonzero hot_secs");
}

static void
test_u_stpcpy_len_basic(void)
{
	char dst[16];
	char *end = u_stpcpy_len(dst, "abc", 3);
	CHECK(end == dst + 3 && !memcmp(dst, "abc", 3) && dst[3] == '\0',
	      "u_stpcpy_len copies bytes and appends NUL");
}

static void
test_u_stpcpy_len_zero(void)
{
	char dst[4] = {'x', 'x', 'x', 'x'};
	char *end = u_stpcpy_len(dst, "abc", 0);
	CHECK(end == dst && dst[0] == '\0', "u_stpcpy_len zero length writes NUL");
}

static void
test_path_sysfs_resolve_existing(void)
{
	char *p = path_sysfs_resolve(sysfs_like_path);
	CHECK(p == sysfs_like_path, "existing sysfs path returned unchanged");
}

static void
test_path_sysfs_resolve_non_sysfs(void)
{
	CHECK(path_sysfs_resolve("/tmp/opencode/cfan-fixture/no-such-file") == NULL,
	      "non-sysfs missing path has no match");
}

static void
test_path_sysfs_resolve_glob(void)
{
	wrap_access_fail_path = sysfs_like_path;
	wrap_glob_mode = 1;
	wrap_glob_result = sysfs_resolved_path;
	char *p = path_sysfs_resolve(sysfs_like_path);
	clear_wrappers();
	CHECK(p != NULL && p != sysfs_like_path && !strcmp(p, sysfs_resolved_path),
	      "glob hit returns malloc'd resolved path");
	free(p);
}

static void
test_path_sysfs_resolve_glob_nomatch(void)
{
	wrap_access_fail_path = sysfs_like_path;
	wrap_glob_mode = 2;
	char *p = path_sysfs_resolve(sysfs_like_path);
	clear_wrappers();
	CHECK(p == NULL, "glob nomatch returns NULL");
}

static void
test_path_sysfs_resolve_glob_error(void)
{
	wrap_access_fail_path = sysfs_like_path;
	wrap_glob_mode = 3;
	char *p = path_sysfs_resolve(sysfs_like_path);
	clear_wrappers();
	CHECK(p == NULL, "glob error returns NULL");
}

static unsigned int
temp_fail_source(void)
{
	return (unsigned int)-1;
}

static unsigned int
temp_fixed_source(void)
{
	return 77;
}

static void
test_temp_sysfs_max_valid(void)
{
	/* spec_c_temp_sysfs_max_get */
	fixture_reset();
	c_temp_fds[0] = open(temp_paths[0], O_RDONLY);
	c_temp_fds[1] = open(sysfs_resolved_path, O_RDONLY);
	CHECK(c_temp_sysfs_max_get() == 72, "sysfs max of two sensors");
	CHECK(global_temp_cpu_max == 55, "cpu max updated from cpu sensor");
}

static void
test_temp_sysfs_max_all_fail(void)
{
	fixture_reset();
	global_temp_cpu_max = 33;
	CHECK(c_temp_sysfs_max_get() == (unsigned int)-1, "all sysfs sensors failed");
	CHECK(global_temp_cpu_max == 33, "failed read keeps previous cpu max");
}

static void
test_temp_sysfs_max_partial(void)
{
	fixture_reset();
	c_temp_fds[1] = open(sysfs_resolved_path, O_RDONLY);
	CHECK(c_temp_sysfs_max_get() == 72, "one failed sysfs sensor is skipped");
}

static void
test_temp_max_valid(void)
{
	/* spec_c_temp_max_get */
	fixture_reset();
	c_temp_fds[0] = open(temp_paths[0], O_RDONLY);
	CHECK(c_temp_max_get() == 72, "max across sysfs and NVML sources");
}

static void
test_temp_max_all_fail(void)
{
	fixture_reset();
	c_table_fn_temps[0] = temp_fail_source;
	c_table_fn_temps[1] = temp_fail_source;
	CHECK(c_temp_max_get() == (unsigned int)-1, "all temperature sources failed");
}

static void
test_temp_max_partial(void)
{
	fixture_reset();
	c_table_fn_temps[0] = temp_fail_source;
	c_table_fn_temps[1] = temp_fixed_source;
	CHECK(c_table_fn_temps[1]() == 77, "fixed temperature source");
	CHECK(c_temp_max_get() == 77, "one temperature source failed");
}

static void
test_gets_len_valid(void)
{
	fixture_reset();
	char buf[16];
	unsigned int len = sizeof(buf);
	CHECK(c_gets_len(fan_paths[0], buf, &len) == 0, "gets len success");
	CHECK(len == 2 && buf[0] == '5' && buf[1] == '1' && buf[2] == '\0',
	      "gets len content and NUL termination");
}

static void
test_gets_len_missing(void)
{
	CHECK(c_gets_len("/tmp/opencode/cfan-fixture/no-such-file", (char[8]){0},
	                 (unsigned int[1]){8}) == -1, "gets len missing file");
}

static void
test_gets_len_empty(void)
{
	fixture_reset();
	write_file(fan_paths[0], "", 0);
	char buf[8];
	unsigned int len = sizeof(buf);
	CHECK(c_gets_len(fan_paths[0], buf, &len) == -1, "gets len empty file");
}

static void
test_gets_len_truncated(void)
{
	fixture_reset();
	write_file(fan_paths[0], "123456789\n", 10);
	char buf[4];
	unsigned int len = sizeof(buf);
	CHECK(c_gets_len(fan_paths[0], buf, &len) == 0, "gets len truncated line");
	CHECK(len == 3 && buf[0] == '1' && buf[1] == '2' && buf[2] == '3',
	      "gets len respects capacity");
}

static void
test_fanspeed_get_valid(void)
{
	fixture_reset();
	write_file(fan_paths[0], "123\n", 4);
	CHECK(c_fanspeed_get(fan_paths[0]) == 123, "fanspeed parse");
}

static void
test_fanspeed_get_missing(void)
{
	CHECK(c_fanspeed_get("/tmp/opencode/cfan-fixture/no-such-file") == (unsigned int)-1,
	      "fanspeed missing file");
}

static void
test_fanspeed_max_valid(void)
{
	/* spec_c_fanspeed_max_get */
	fixture_reset();
	write_file(fan_paths[0], "77\n", 3);
	write_file(fan_paths[1], "123\n", 4);
	CHECK(c_fanspeed_max_get() == 123, "fanspeed max across fans");
}

static void
child_fanspeed_max_fail(void)
{
	fixture_reset();
	c_table_fans[0] = "/tmp/opencode/cfan-fixture/no-such-file";
	(void)c_fanspeed_max_get();
}

static void
test_fanspeed_max_fail_child(void)
{
	EXPECT_ABORT(run_child(child_fanspeed_max_fail), "fanspeed max read failure terminates");
}

static void
test_puts_len_create(void)
{
	fixture_reset();
	const char *target = "/tmp/opencode/cfan-fixture/puts-test";
	unlink_if_possible(target);
	CHECK(c_puts_len(target, O_CREAT | O_EXCL, "abc", 3, 0644) == 0, "puts len create");
	char buf[16];
	CHECK(read_file(target, buf, sizeof(buf)) == 3 && !strcmp(buf, "abc"), "puts len content");
	struct stat st;
	CHECK(stat(target, &st) == 0 && (st.st_mode & 0777) == 0644, "puts len mode");
	unlink_if_possible(target);
}

static void
test_puts_len_missing_dir(void)
{
	CHECK(c_puts_len("/tmp/opencode/no-such-dir/file", O_CREAT, "x", 1, 0644) == -1,
	      "puts len missing directory");
}

static void
test_puts_len_devfull(void)
{
	CHECK(c_puts_len("/dev/full", O_TRUNC, "x", 1, 0) == -1,
	      "puts len short write failure");
}

static void
test_puts_len_zero(void)
{
	fixture_reset();
	const char *target = "/tmp/opencode/cfan-fixture/puts-zero";
	unlink_if_possible(target);
	CHECK(c_puts_len(target, O_CREAT | O_TRUNC, "", 0, 0644) == 0, "puts len zero length");
	struct stat st;
	CHECK(stat(target, &st) == 0 && st.st_size == 0, "puts len empty file");
	unlink_if_possible(target);
}

static void
test_putchar_valid(void)
{
	fixture_reset();
	CHECK(c_putchar(fan_enable_paths[0], 0, PWM_ENABLE_MANUAL) == 0, "putchar success");
	char buf[8];
	CHECK(read_file(fan_enable_paths[0], buf, sizeof(buf)) >= 1 && buf[0] == '1',
	      "putchar content");
}

static void
test_putchar_fail(void)
{
	CHECK(c_putchar("/tmp/opencode/no-such-dir/file", 0, '2') == -1, "putchar bad path");
}

static void
test_speeds_set_all(void)
{
	fixture_reset();
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i)
		c_fan_fds[i] = open(fan_paths[i], O_WRONLY | O_TRUNC);
	CHECK(c_speeds_set(123) == 0, "speeds set return");
	char buf[16];
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i) {
		CHECK(read_file(fan_paths[i], buf, sizeof(buf)) == 4 && !strcmp(buf, "123\n"),
		      "speeds set writes all fans");
		CHECK(lseek(c_fan_fds[i], 0, SEEK_CUR) == 0, "speeds set keeps offset at zero");
	}
}

static void
test_speeds_set_bounds(void)
{
	fixture_reset();
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i)
		c_fan_fds[i] = open(fan_paths[i], O_WRONLY | O_TRUNC);
	CHECK(c_speeds_set(0) == 0, "speed zero");
	char buf[16];
	CHECK(read_file(fan_paths[0], buf, sizeof(buf)) == 2 && !strcmp(buf, "0\n"), "speed zero text");
	CHECK(c_speeds_set(255) == 0, "speed 255");
	CHECK(read_file(fan_paths[0], buf, sizeof(buf)) == 4 && !strcmp(buf, "255\n"), "speed 255 text");
}

static void
test_speeds_set_offset_unchanged(void)
{
	fixture_reset();
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i)
		c_fan_fds[i] = open(fan_paths[i], O_RDWR | O_TRUNC);
	CHECK(lseek(c_fan_fds[0], 5, SEEK_SET) == 5, "offset setup");
	CHECK(c_speeds_set(66) == 0, "speeds set with moved offset");
	CHECK(lseek(c_fan_fds[0], 0, SEEK_CUR) == 5, "pwrite leaves fd offset unchanged");
}

static void
child_speeds_set_fail(void)
{
	fixture_reset();
	c_fan_fds[0] = -1;
	(void)c_speeds_set(10);
}

static void
test_speeds_set_fail_child(void)
{
	EXPECT_ABORT(run_child(child_speeds_set_fail), "bad fan fd terminates");
}

static void
setup_cleanup_state(void)
{
	fixture_reset();
	ensure_runtime();
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i) {
		c_fan_fds[i] = open(fan_paths[i], O_WRONLY | O_TRUNC);
		write_file(fan_paths[i], "51\n", 3);
		write_file(fan_enable_paths[i], "1\n", 2);
	}
}

static void
test_mode_setup_medium(void)
{
	fixture_reset();
	temptospeed = c_table_temptospeed_med;
	c_mode_setup();
	char buf[16];
	CHECK(read_file(CFAN_PATH "/" CFAN_FILE_LOCK, buf, sizeof(buf)) == 0,
	      "lock file created");
	CHECK(read_file(CFAN_PATH "/" CFAN_FILE_CURVE, buf, sizeof(buf)) == 7
	      && !strcmp(buf, "medium\n"), "medium curve file");
}

static void
test_mode_setup_high(void)
{
	fixture_reset();
	temptospeed = c_table_temptospeed_high;
	c_mode_setup();
	char buf[16];
	CHECK(read_file(CFAN_PATH "/" CFAN_FILE_CURVE, buf, sizeof(buf)) == 5
	      && !strcmp(buf, "high\n"), "high curve file");
}

static void
child_mode_setup_again(void)
{
	(void)c_mode_setup();
}

static void
test_mode_setup_second_instance(void)
{
	fixture_reset();
	temptospeed = c_table_temptospeed_med;
	c_mode_setup();
	char *out = NULL;
	size_t len = 0;
	int status = capture_child(child_mode_setup_again, STDERR_FILENO, &out, &len);
	EXPECT_EXIT(status, EXIT_FAILURE, "second instance exits failure");
	CHECK(out != NULL && strstr(out, "another instance") != NULL,
	      "second instance message");
	free(out);
}

static void
test_mode_cleanup(void)
{
	fixture_reset();
	ensure_runtime();
	write_file(CFAN_PATH "/" CFAN_FILE_CURVE, "high\n", 5);
	write_file(CFAN_PATH "/" CFAN_FILE_LOCK, "", 0);
	c_mode_cleanup();
	CHECK(access(CFAN_PATH "/" CFAN_FILE_CURVE, F_OK) == -1, "curve file removed");
	CHECK(access(CFAN_PATH "/" CFAN_FILE_LOCK, F_OK) == -1, "lock file removed");
	CHECK(access(CFAN_PATH, F_OK) == -1, "runtime dir removed");
	c_mode_cleanup();
}

static void
test_cleanup_all_valid(void)
{
	setup_cleanup_state();
	c_cleanup();
	char buf[16];
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i) {
		CHECK(read_file(fan_paths[i], buf, sizeof(buf)) == 3 && !strcmp(buf, "60\n"),
		      "cleanup writes default speed");
		CHECK(read_file(fan_enable_paths[i], buf, sizeof(buf)) >= 1
		      && buf[0] == PWM_ENABLE_AUTO, "cleanup restores auto mode");
		CHECK(fcntl(c_fan_fds[i], F_GETFD) == -1, "cleanup closes fan fds");
	}
	CHECK(access(CFAN_PATH "/" CFAN_FILE_LOCK, F_OK) == -1, "cleanup removes lock");
}

static void
test_cleanup_invalid_fds(void)
{
	setup_cleanup_state();
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i)
		c_fan_fds[i] = -1;
	c_cleanup();
	char buf[16];
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i) {
		CHECK(read_file(fan_paths[i], buf, sizeof(buf)) == 3 && !strcmp(buf, "51\n"),
		      "invalid fds skip default speed write");
		CHECK(read_file(fan_enable_paths[i], buf, sizeof(buf)) >= 1
		      && buf[0] == PWM_ENABLE_AUTO, "auto mode still restored");
	}
}

static void
test_cleanup_mixed_fds(void)
{
	setup_cleanup_state();
	c_fan_fds[2] = -1;
	c_cleanup();
	char buf[16];
	CHECK(read_file(fan_paths[0], buf, sizeof(buf)) == 3 && !strcmp(buf, "51\n"),
	      "mixed fds skip all speed writes");
	CHECK(read_file(fan_paths[3], buf, sizeof(buf)) == 3 && !strcmp(buf, "51\n"),
	      "mixed fds skip later speed writes");
	CHECK(read_file(fan_enable_paths[2], buf, sizeof(buf)) >= 1
	      && buf[0] == PWM_ENABLE_AUTO, "mixed fds restore auto mode");
}

static void
child_exit(void)
{
	setup_cleanup_state();
	c_exit(42);
}

static void
test_exit_abort_restores_auto(void)
{
	int status = run_child(child_exit);
	EXPECT_ABORT(status, "c_exit aborts regardless of status argument");
	char buf[16];
	CHECK(read_file(fan_enable_paths[0], buf, sizeof(buf)) >= 1
	      && buf[0] == PWM_ENABLE_AUTO, "c_exit restores auto mode");
}

static void
test_sig_handler_sets_flag(void)
{
	fixture_reset();
	c_sig_handler(SIGTERM);
	CHECK(c_sig_caught == 1, "signal handler sets flag");
	c_sig_handler(SIGHUP);
	CHECK(c_sig_caught == 1, "signal handler idempotent");
}

static void
test_sig_setup_installs(void)
{
	fixture_reset();
	struct sigaction old_term, old_int, old_hup;
	CHECK(sigaction(SIGTERM, NULL, &old_term) == 0, "save SIGTERM");
	CHECK(sigaction(SIGINT, NULL, &old_int) == 0, "save SIGINT");
	CHECK(sigaction(SIGHUP, NULL, &old_hup) == 0, "save SIGHUP");
	c_sig_setup();
	struct sigaction current;
	const int signals[] = {SIGTERM, SIGINT, SIGHUP};
	for (unsigned int i = 0; i < LEN(signals); ++i) {
		CHECK(sigaction(signals[i], NULL, &current) == 0, "query handler");
		CHECK(current.sa_handler == c_sig_handler, "signal handler installed");
	}
	(void)sigaction(SIGTERM, &old_term, NULL);
	(void)sigaction(SIGINT, &old_int, NULL);
	(void)sigaction(SIGHUP, &old_hup, NULL);
}

static void
child_sig_setup_fail(void)
{
	fixture_reset();
	wrap_signal_fail_at = 1;
	c_sig_setup();
}

static void
test_sig_setup_failure(void)
{
	EXPECT_ABORT(run_child(child_sig_setup_fail), "signal registration failure terminates");
}

static void
test_paths_sysfs_resolve_unchanged(void)
{
	fixture_reset();
	c_table_fans[0] = sysfs_like_path;
	c_table_fans_enable[0] = sysfs_like_path;
	c_table_temps[0] = sysfs_like_path;
	c_paths_sysfs_resolve();
	CHECK(c_table_fans[0] == sysfs_like_path, "fan path unchanged");
	CHECK(c_table_fans_enable[0] == sysfs_like_path, "enable path unchanged");
	CHECK(c_table_temps[0] == sysfs_like_path, "temp path unchanged");
}

static void
test_paths_sysfs_resolve_global_update(void)
{
	fixture_reset();
	c_table_temps[0] = sysfs_like_path;
	wrap_access_fail_path = sysfs_like_path;
	wrap_glob_mode = 1;
	wrap_glob_result = sysfs_resolved_path;
	c_paths_sysfs_resolve();
	clear_wrappers();
	CHECK(c_table_temps[0] != sysfs_like_path, "resolved path replaced in table");
	CHECK(!strcmp(c_table_temps[0], sysfs_resolved_path), "resolved path contents");
}

static void
child_paths_sysfs_resolve_fail(void)
{
	fixture_reset();
	c_table_temps[0] = sysfs_like_path;
	wrap_access_fail_path = sysfs_like_path;
	wrap_glob_mode = 3;
	c_paths_sysfs_resolve();
}

static void
test_paths_sysfs_resolve_failure(void)
{
	EXPECT_ABORT(run_child(child_paths_sysfs_resolve_fail), "path resolution failure terminates");
}

static void
test_fans_enable_valid(void)
{
	fixture_reset();
	c_fans_enable();
	char buf[16];
	for (unsigned int i = 0; i < LEN(c_table_fans_enable); ++i) {
		CHECK(read_file(fan_enable_paths[i], buf, sizeof(buf)) >= 1
		      && buf[0] == PWM_ENABLE_MANUAL, "fans enabled manually");
	}
}

static void
child_fans_enable_fail(void)
{
	fixture_reset();
	c_table_fans_enable[2] = "/tmp/opencode/no-such-dir/pwm_enable";
	c_fans_enable();
}

static void
test_fans_enable_failure(void)
{
	int status = run_child(child_fans_enable_fail);
	CHECK(WIFSIGNALED(status), "fan enable failure terminates process");
}

static void
test_init_retry_success(void)
{
	fixture_reset();
	int p[2];
	if (pipe(p) == -1) { fail("pipe"); return; }
	wrap_open_fail_path = temp_paths[0];
	wrap_open_fail_left = 2;
	wrap_open_log_fd = p[1];
	wrap_nanosleep_mode = 1;
	c_init();
	close(p[1]);
	char attempts[32] = "";
	ssize_t n = read(p[0], attempts, sizeof(attempts) - 1);
	close(p[0]);
	clear_wrappers();
	CHECK(n == 3, "temp open retried exactly three times");
	for (unsigned int i = 0; i < LEN(c_temp_fds); ++i)
		CHECK(c_temp_fds[i] != -1, "temp fd opened after retries");
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i)
		CHECK(c_fan_fds[i] != -1, "fan fd opened by init");
	char buf[16];
	CHECK(read_file(fan_enable_paths[0], buf, sizeof(buf)) >= 1
	      && buf[0] == PWM_ENABLE_MANUAL, "init enables manual control");
}

static void
child_init_permanent_fail(void)
{
	fixture_reset();
	wrap_open_fail_path = temp_paths[0];
	wrap_open_fail_left = -1;
	wrap_nanosleep_mode = 1;
	wrap_open_log_fd = child_log_fd;
	c_init();
}

static void
test_init_retry_failure(void)
{
	int p[2];
	if (pipe(p) == -1) { fail("pipe"); return; }
	child_log_fd = p[1];
	int status = run_child(child_init_permanent_fail);
	child_log_fd = -1;
	close(p[1]);
	char attempts[64] = "";
	ssize_t n = read(p[0], attempts, sizeof(attempts) - 1);
	close(p[0]);
	clear_wrappers();
	EXPECT_ABORT(status, "exhausted temp open retries terminate");
	CHECK(n == 10, "ten temp open attempts before abort");
}

static unsigned char test_curve[120];

static void
test_speed_get_curve(void)
{
	fixture_reset();
	for (unsigned int i = 0; i < LEN(test_curve); ++i)
		test_curve[i] = (unsigned char)((i * 2) & 0xff);
	temptospeed = test_curve;
	CHECK(c_speed_get(55) == 110, "speed selected from active curve");
	CHECK(c_speed_get(0) == 0 && c_speed_get(119) == 238, "curve endpoints");
}

static void
test_temp_write_format(void)
{
	fixture_reset();
	ensure_runtime();
	int fd = open(temp_paths[0], O_RDWR | O_TRUNC);
	if (fd == -1) { fail("open"); return; }
	unsigned int old_len = 0;
	CHECK(c_temp_write(fd, 55, &old_len) == 0, "temp write return");
	CHECK(old_len == 6, "temp write length tracking");
	char buf[16];
	CHECK(read_file(temp_paths[0], buf, sizeof(buf)) == 6 && !strcmp(buf, "55000\n"),
	      "temp write millidegree format");
	close(fd);
}

static void
test_temp_write_truncate_on_size_change(void)
{
	fixture_reset();
	write_file(temp_paths[0], "55000\nJUNK", 10);
	int fd = open(temp_paths[0], O_RDWR);
	unsigned int old_len = 6;
	CHECK(c_temp_write(fd, 100, &old_len) == 0, "temp write 100C");
	CHECK(old_len == 7, "temp write updated length");
	char buf[16];
	CHECK(read_file(temp_paths[0], buf, sizeof(buf)) == 7 && !strcmp(buf, "100000\n"),
	      "temp write truncates when size changes");
	close(fd);
}

static void
test_temp_write_no_truncate_same_size(void)
{
	fixture_reset();
	write_file(temp_paths[0], "55000\nJUNK", 10);
	int fd = open(temp_paths[0], O_RDWR);
	unsigned int old_len = 6;
	CHECK(c_temp_write(fd, 55, &old_len) == 0, "temp write same size");
	char buf[32];
	CHECK(read_file(temp_paths[0], buf, sizeof(buf)) == 10 && !strcmp(buf, "55000\nJUNK"),
	      "temp write skips ftruncate when size is unchanged");
	close(fd);
}

static void
child_temp_write_fail(void)
{
	fixture_reset();
	int fd = open(temp_paths[0], O_RDONLY);
	unsigned int old_len = 0;
	(void)c_temp_write(fd, 55, &old_len);
}

static void
test_temp_write_failure(void)
{
	EXPECT_ABORT(run_child(child_temp_write_fail), "temp write ftruncate failure terminates");
}

static void
test_temp_cpu_init(void)
{
	fixture_reset();
	ensure_runtime();
	int fd = c_temp_cpu_init();
	CHECK(fd >= 0, "temp cpu init returns fd");
	struct stat st;
	CHECK(stat(CFAN_PATH "/" CFAN_FILE_TEMP_CPU, &st) == 0
	      && (st.st_mode & 0777) == 0644, "temp cpu file mode");
	close(fd);
}

static void
child_temp_cpu_init_fail(void)
{
	fixture_reset();
	remove_runtime();
	(void)c_temp_cpu_init();
}

static void
test_temp_cpu_init_failure(void)
{
	EXPECT_ABORT(run_child(child_temp_cpu_init_fail), "temp cpu init failure terminates");
}

static void
test_mainloop_one_iteration(void)
{
	fixture_reset();
	ensure_runtime();
	fake_nvml.temps[0] = 40;
	fake_nvml.temps[1] = 40;
	c_temp_fds[0] = open(temp_paths[0], O_RDONLY);
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i)
		c_fan_fds[i] = open(fan_paths[i], O_WRONLY);
	wrap_nanosleep_mode = 2;
	c_mainloop();
	clear_wrappers();
	char buf[16];
	CHECK(read_file(fan_paths[0], buf, sizeof(buf)) == 3 && !strcmp(buf, "55\n"),
	      "mainloop applies curve speed through ramp");
	CHECK(read_file(CFAN_PATH "/" CFAN_FILE_TEMP_CPU, buf, sizeof(buf)) == 6
	      && !strcmp(buf, "55000\n"), "mainloop writes CPU temp output");
}

static void
test_mainloop_equal_speed(void)
{
	fixture_reset();
	ensure_runtime();
	fake_nvml.temps[0] = 40;
	fake_nvml.temps[1] = 40;
	c_temp_fds[0] = open(temp_paths[0], O_RDONLY);
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i) {
		write_file(fan_paths[i], "106\n", 4);
		c_fan_fds[i] = open(fan_paths[i], O_WRONLY);
	}
	wrap_nanosleep_mode = 2;
	c_mainloop();
	clear_wrappers();
	char buf[16];
	CHECK(read_file(fan_paths[0], buf, sizeof(buf)) == 4 && !strcmp(buf, "106\n"),
	      "equal speed skips redundant PWM write");
	CHECK(read_file(CFAN_PATH "/" CFAN_FILE_TEMP_CPU, buf, sizeof(buf)) == 6,
	      "equal speed still updates temp output");
}

static unsigned char bad_curve[1] = {0};

static void
child_mainloop_bad_ramp(void)
{
	fixture_reset();
	temptospeed = bad_curve;
	c_mainloop();
}

static void
test_mainloop_bad_ramp(void)
{
	EXPECT_ABORT(run_child(child_mainloop_bad_ramp), "invalid ramp config terminates");
}

static void
test_inits(void)
{
	fixture_reset();
	c_inits();
	for (unsigned int i = 0; i < LEN(c_temp_fds); ++i)
		CHECK(c_temp_fds[i] != -1, "c_inits opens temp sensors");
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i)
		CHECK(c_fan_fds[i] != -1, "c_inits opens fan outputs");
	char buf[16];
	CHECK(read_file(fan_enable_paths[0], buf, sizeof(buf)) >= 1
	      && buf[0] == PWM_ENABLE_MANUAL, "c_inits enables manual control");
	CHECK(fake_nvml.init_calls >= 2, "c_inits invokes configured init callbacks");
}

static void
child_cfan_help(void)
{
	char *argv[] = {"cfan", "--help", NULL};
	(void)cfan_main(2, argv);
}

static void
test_cfan_main_help(void)
{
	char *out = NULL;
	size_t len = 0;
	int status = capture_child(child_cfan_help, STDOUT_FILENO, &out, &len);
	EXPECT_EXIT(status, 0, "cfan --help exits success");
	CHECK(out != NULL && strstr(out, "Usage: cfan") != NULL, "cfan --help prints usage");
	free(out);
}

static void
child_cfan_invalid(void)
{
	char *argv[] = {"cfan", "--bogus", NULL};
	(void)cfan_main(2, argv);
}

static void
test_cfan_main_invalid(void)
{
	char *out = NULL;
	size_t len = 0;
	int status = capture_child(child_cfan_invalid, STDERR_FILENO, &out, &len);
	EXPECT_EXIT(status, EXIT_FAILURE, "invalid option exits failure");
	CHECK(out != NULL && strstr(out, "Usage: cfan") != NULL, "invalid option prints usage");
	free(out);
}

static void
child_cfan_medium(void)
{
	fixture_reset();
	c_sig_caught = 1;
	char *argv[] = {"cfan", "--medium", NULL};
	(void)cfan_main(2, argv);
}

static void
test_cfan_main_medium(void)
{
	char *out = NULL;
	size_t len = 0;
	int status = capture_child(child_cfan_medium, STDOUT_FILENO, &out, &len);
	EXPECT_EXIT(status, 0, "cfan --medium exits success");
	CHECK(out != NULL && strstr(out, "medium fan speed") != NULL, "medium option message");
	free(out);
	char buf[16];
	CHECK(read_file(fan_enable_paths[0], buf, sizeof(buf)) >= 1
	      && buf[0] == PWM_ENABLE_AUTO, "cfan main restores auto mode");
	CHECK(access(CFAN_PATH "/" CFAN_FILE_LOCK, F_OK) == -1, "cfan main removes lock");
}

static void
child_cfan_high(void)
{
	fixture_reset();
	c_sig_caught = 1;
	char *argv[] = {"cfan", "--high", NULL};
	(void)cfan_main(2, argv);
}

static void
test_cfan_main_high(void)
{
	char *out = NULL;
	size_t len = 0;
	int status = capture_child(child_cfan_high, STDOUT_FILENO, &out, &len);
	EXPECT_EXIT(status, 0, "cfan --high exits success");
	CHECK(out != NULL && strstr(out, "high fan speed") != NULL, "high option message");
	free(out);
}

static unsigned char print_test_table[120];

static void
call_print_table(void)
{
	print_table(print_test_table);
}

static void
test_print_table_markers(void)
{
	fixture_reset();
	memset(print_test_table, 0, sizeof(print_test_table));
	print_test_table[0] = 255;
	size_t len = 0;
	char *out = capture_output(call_print_table, &len);
	CHECK(out != NULL, "print_table capture");
	CHECK(out && strstr(out, "0c ") && strstr(out, "119c ") && strstr(out, "x 100%"),
	      "print_table renders full-scale marker and rows");
	free(out);
}

static void
test_print_table_zero_table(void)
{
	fixture_reset();
	memset(print_test_table, 0, sizeof(print_test_table));
	size_t len = 0;
	char *out = capture_output(call_print_table, &len);
	CHECK(out && strstr(out, " 0%") && len > 1000, "print_table zero curve output");
	free(out);
}

static void
test_find_curve_selection(void)
{
	fixture_reset();
	ensure_runtime();
	write_file(CFAN_PATH "/" CFAN_FILE_CURVE, "medium\n", 7);
	CHECK(find_curve() == c_table_temptospeed_med, "find_curve medium");
	write_file(CFAN_PATH "/" CFAN_FILE_CURVE, "high\n", 5);
	CHECK(find_curve() == c_table_temptospeed_high, "find_curve high");
	write_file(CFAN_PATH "/" CFAN_FILE_CURVE, "unknown\n", 8);
	CHECK(find_curve() == FAN_CURVE_DEFAULT, "find_curve default fallback");
}

static void
child_find_curve_missing(void)
{
	fixture_reset();
	remove_runtime();
	(void)find_curve();
}

static void
test_find_curve_missing(void)
{
	int status = run_child(child_find_curve_missing);
	CHECK(WIFSIGNALED(status), "find_curve missing file terminates");
}

static void
child_cfan_print_main(void)
{
	fixture_reset();
	ensure_runtime();
	write_file(CFAN_PATH "/" CFAN_FILE_CURVE, "high\n", 5);
	(void)cfan_print_main();
}

static void
test_cfan_print_main(void)
{
	char *out = NULL;
	size_t len = 0;
	int status = capture_child(child_cfan_print_main, STDOUT_FILENO, &out, &len);
	EXPECT_EXIT(status, 0, "cfan-print main exits success");
	CHECK(out != NULL && len > 1000 && strstr(out, "0c ") != NULL,
	      "cfan-print main prints curve");
	free(out);
}

static void
test_curve_points_and_macro(void)
{
	CHECK(TO_PWM(20) == 510 && TO_PWM(100) == 2550 && TO_PWM(0) == 0,
	      "TO_PWM scales by 25.5");
	CHECK(points_med[0][0] == 45 && points_med[0][1] == TO_PWM(20),
	      "first medium curve point");
	CHECK(points_med[3][0] == 82 && points_med[3][1] == TO_PWM(100),
	      "last medium curve point");
	CHECK(points_med[4] == NULL, "points_med terminator");
}

static void
test_curve_interpolate_points_med(void)
{
	unsigned char table[120] = {0};
	curve_interpolate(table, (int)LEN(table), points_med);
	CHECK(table[0] == (unsigned char)TO_PWM(20)
	      && table[45] == (unsigned char)TO_PWM(20), "lower curve clamp");
	CHECK(table[60] == 255 && table[70] == 255,
	      "computed speeds above 255 clamp during interpolation");
	CHECK(table[82] == (unsigned char)TO_PWM(100)
	      && table[119] == (unsigned char)TO_PWM(100), "upper curve clamp");
}

static void
test_curve_interpolate_empty(void)
{
	unsigned char table[8];
	memset(table, 0xff, sizeof(table));
	int *empty[] = {NULL};
	curve_interpolate(table, (int)LEN(table), empty);
	for (unsigned int i = 0; i < LEN(table); ++i)
		CHECK(table[i] == 0, "empty point list yields zero curve");
}

static void
test_curve_interpolate_single(void)
{
	unsigned char table[8] = {0};
	int single_a[] = {5, 77};
	int *single[] = {single_a, NULL};
	curve_interpolate(table, (int)LEN(table), single);
	for (unsigned int i = 0; i < LEN(table); ++i)
		CHECK(table[i] == 77, "single point yields constant curve");
}

static void
test_curve_interpolate_duplicate_x(void)
{
	unsigned char table[8] = {0};
	int first[] = {5, 10};
	int second[] = {5, 20};
	int third[] = {10, 30};
	int *points[] = {first, second, third, NULL};
	curve_interpolate(table, (int)LEN(table), points);
	CHECK(table[6] == 22, "duplicate temperature uses next distinct point");
}

static void
test_curve_interpolate_clamp(void)
{
	unsigned char low_table[16] = {0};
	int low_first[] = {0, -100};
	int low_second[] = {10, 100};
	int *low_points[] = {low_first, low_second, NULL};
	curve_interpolate(low_table, (int)LEN(low_table), low_points);
	CHECK(low_table[0] == (unsigned char)-100, "endpoint speed is not clamped");
	CHECK(low_table[1] == 0, "computed negative speed clamps to zero");

	unsigned char high_table[16] = {0};
	int high_first[] = {0, 200};
	int high_second[] = {10, 500};
	int *high_points[] = {high_first, high_second, NULL};
	curve_interpolate(high_table, (int)LEN(high_table), high_points);
	CHECK(high_table[9] == 255, "computed overspeed clamps to 255");
	CHECK(high_table[10] == (unsigned char)500, "endpoint speed wraps to unsigned char");
}

static void
call_nv_die_success(void)
{
	NV_DIE_GRACEFUL(NVML_SUCCESS);
}

static void
call_nv_die_failure(void)
{
	NV_DIE_GRACEFUL(NVML_ERROR_FAKE);
}

static void
test_nv_die_graceful_macro(void)
{
	fixture_reset();
	char *out = NULL;
	size_t len = 0;
	int status = capture_child(call_nv_die_success, STDERR_FILENO, &out, &len);
	EXPECT_ABORT(status, "NV_DIE_GRACEFUL terminates on success code");
	CHECK(len == 0, "NV_DIE_GRACEFUL prints nothing for success code");
	free(out);

	status = capture_child(call_nv_die_failure, STDERR_FILENO, &out, &len);
	EXPECT_ABORT(status, "NV_DIE_GRACEFUL terminates on failure code");
	CHECK(out && strstr(out, "fake nvml error") != NULL,
	      "NV_DIE_GRACEFUL prints NVML error string");
	free(out);
}

static void
test_use_nvml_temperature_v_flag(void)
{
#if USE_NVML_DEVICEGETTEMPERATUREV
	CHECK(USE_NVML_DEVICEGETTEMPERATUREV == 1, "versioned API flag enabled");
#else
	CHECK(USE_NVML_DEVICEGETTEMPERATUREV == 0, "legacy API flag enabled");
#endif
}

static void
test_nv_nvmlDeviceGetTemperature(void)
{
	fixture_reset();
	unsigned int temp = 0;
	const nvmlReturn_t ret = nv_nvmlDeviceGetTemperature(100, NVML_TEMPERATURE_GPU, &temp);
	CHECK(ret == NVML_SUCCESS && temp == 45, "nv temperature helper reads fake GPU");
#if USE_NVML_DEVICEGETTEMPERATUREV
	CHECK(fake_nvml.temp_v_calls == 1 && fake_nvml.temp_legacy_calls == 0,
	      "versioned temperature API selected");
	CHECK(fake_nvml.last_version == nvmlTemperature_v1, "versioned struct reports v1");
#else
	CHECK(fake_nvml.temp_legacy_calls == 1 && fake_nvml.temp_v_calls == 0,
	      "legacy temperature API selected");
#endif
	CHECK(fake_nvml.last_sensor == NVML_TEMPERATURE_GPU, "GPU sensor selector forwarded");
}

static void
test_nv_nvmlDeviceGetTemperature_failure(void)
{
	fixture_reset();
	fake_nvml.temp_ret = NVML_ERROR_FAKE;
	unsigned int temp = 0;
	const nvmlReturn_t ret = nv_nvmlDeviceGetTemperature(100, NVML_TEMPERATURE_GPU, &temp);
	CHECK(ret == NVML_ERROR_FAKE, "NVML temperature failure is returned to caller");
}

static void
test_nv_init(void)
{
	fixture_reset();
	free(nv_device);
	nv_device = NULL;
	nv_device_count = 0;
	nv_inited = 0;
	fake_nvml_reset();
	nv_init();
	CHECK(fake_nvml.init_calls == 1, "nv_init calls nvmlInit once");
	CHECK(fake_nvml.count_calls == 1, "nv_init queries device count");
	CHECK(nv_device_count == 2 && fake_nvml.handle_calls == 2, "nv_init populates handles");
	CHECK(nv_device != NULL && nv_device[0] == 100 && nv_device[1] == 101,
	      "nv_init stores handles");
	CHECK(nv_inited == 1, "nv_init marks NVML initialized");
}

static void
child_nv_init_fail(int flag)
{
	fixture_reset();
	free(nv_device);
	nv_device = NULL;
	nv_inited = 0;
	fake_nvml_reset();
	switch (flag) {
	case 0: fake_nvml.init_ret = NVML_ERROR_FAKE; break;
	case 1: fake_nvml.count_ret = NVML_ERROR_FAKE; break;
	case 2: fake_nvml.handle_ret = NVML_ERROR_FAKE; break;
	default: wrap_calloc_fail = 1; break;
	}
	nv_init();
}

static void
child_nv_init_init_fail(void) { child_nv_init_fail(0); }
static void
child_nv_init_count_fail(void) { child_nv_init_fail(1); }
static void
child_nv_init_handle_fail(void) { child_nv_init_fail(2); }
static void
child_nv_init_calloc_fail(void) { child_nv_init_fail(3); }

static void
test_nv_init_failures(void)
{
	EXPECT_ABORT(run_child(child_nv_init_init_fail), "nvmlInit failure terminates");
	EXPECT_ABORT(run_child(child_nv_init_count_fail), "device count failure terminates");
	EXPECT_ABORT(run_child(child_nv_init_handle_fail), "device handle failure terminates");
	EXPECT_ABORT(run_child(child_nv_init_calloc_fail), "device allocation failure terminates");
}

static void
test_nv_cleanup(void)
{
	fixture_reset();
	fake_nvml_reset();
	const int before = fake_nvml.shutdown_calls;
	nv_cleanup();
	CHECK(fake_nvml.shutdown_calls == before + 1, "nv_cleanup shuts down initialized NVML");
	nv_device = NULL;
	nv_inited = 0;

	fake_nvml_reset();
	nv_cleanup();
	CHECK(fake_nvml.shutdown_calls == 0, "nv_cleanup skips shutdown when uninitialized");
}

static void
test_nv_temp_gpu_get_max(void)
{
	fixture_reset();
	fake_nvml_reset();
	CHECK(nv_temp_gpu_get_max() == 72, "GPU max reports hottest device");
	fake_nvml.temps[1] = 30;
	CHECK(nv_temp_gpu_get_max() == 45, "GPU max follows updated temperatures");
	nv_device_count = 0;
	CHECK(nv_temp_gpu_get_max() == 0, "GPU max is zero with no devices");
}

static void
child_nv_temp_gpu_get_max_fail(void)
{
	fixture_reset();
	fake_nvml.temp_ret = NVML_ERROR_FAKE;
	(void)nv_temp_gpu_get_max();
}

static void
test_nv_temp_gpu_get_max_failure(void)
{
	EXPECT_ABORT(run_child(child_nv_temp_gpu_get_max_fail), "GPU max failure terminates");
}

static void
test_integration_sysfs_curve_pwm(void)
{
	fixture_reset();
	ensure_runtime();
	write_file(CFAN_PATH "/" CFAN_FILE_CURVE, "high\n", 5);
	CHECK(find_curve() == c_table_temptospeed_high, "integration selects high curve");
	temptospeed = c_table_temptospeed_high;

	c_table_temps[0] = sysfs_like_path;
	wrap_access_fail_path = sysfs_like_path;
	wrap_glob_mode = 1;
	wrap_glob_result = sysfs_resolved_path;
	c_paths_sysfs_resolve();
	clear_wrappers();

	c_temp_fds[0] = open(sysfs_resolved_path, O_RDONLY);
	fake_nvml.temps[0] = 40;
	fake_nvml.temps[1] = 40;
	c_fans_enable();
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i)
		c_fan_fds[i] = open(fan_paths[i], O_WRONLY);
	wrap_nanosleep_mode = 2;
	c_mainloop();
	clear_wrappers();

	char buf[16];
	CHECK(read_file(fan_paths[0], buf, sizeof(buf)) == 4 && !strcmp(buf, "255\n"),
	      "integration applies full high-curve PWM at 72C");
	CHECK(read_file(CFAN_PATH "/" CFAN_FILE_TEMP_CPU, buf, sizeof(buf)) == 6
	      && !strcmp(buf, "72000\n"), "integration writes resolved sensor temperature");
	CHECK(read_file(fan_enable_paths[0], buf, sizeof(buf)) >= 1
	      && buf[0] == PWM_ENABLE_MANUAL, "integration keeps manual fan control");
}

static void
child_integration_signal_cleanup(void)
{
	fixture_reset();
	ensure_runtime();
	temptospeed = c_table_temptospeed_high;
	c_mode_setup();
	(void)find_curve();

	c_table_temps[0] = sysfs_like_path;
	wrap_access_fail_path = sysfs_like_path;
	wrap_glob_mode = 1;
	wrap_glob_result = sysfs_resolved_path;
	c_paths_sysfs_resolve();
	clear_wrappers();

	c_inits();
	c_sig_setup();
	raise(SIGINT);
	c_sig_handler(SIGINT);
	c_cleanup();
	c_mode_cleanup();
}

static void
test_integration_signal_cleanup(void)
{
	int status = run_child(child_integration_signal_cleanup);
	EXPECT_EXIT(status, 0, "integration signal cleanup exits cleanly");
	char buf[16];
	CHECK(read_file(fan_paths[0], buf, sizeof(buf)) == 3 && !strcmp(buf, "60\n"),
	      "integration restores default PWM");
	CHECK(read_file(fan_enable_paths[0], buf, sizeof(buf)) >= 1
	      && buf[0] == PWM_ENABLE_AUTO, "integration restores PWM_AUTO");
	CHECK(access(CFAN_PATH "/" CFAN_FILE_LOCK, F_OK) == -1, "integration removes lock file");
	CHECK(access(CFAN_PATH "/" CFAN_FILE_CURVE, F_OK) == -1, "integration removes curve file");
}

int
main(void)
{
	struct rlimit no_core = {0, 0};
	(void)setrlimit(RLIMIT_CORE, &no_core);
	(void)setvbuf(stdout, NULL, _IONBF, 0);
	tests_run = 0;
	tests_failed = 0;
	printf("Running tests...\n");
	fixture_reset();
	TEST(test_atou_le3_1digit);
	TEST(test_atou_le3_2digit);
	TEST(test_atou_le3_3digit);
	TEST(test_atou_le3_edge_bounds);
	TEST(test_utoa_le3_1digit);
	TEST(test_utoa_le3_2digit);
	TEST(test_utoa_le3_3digit);
	TEST(test_utoa_le3_edge_bounds);
	TEST(test_temp_fd_get_basic);
	TEST(test_temp_fd_get_nonl);
	TEST(test_temp_fd_get_hundred);
	TEST(test_temp_fd_get_zero);
	TEST(test_temp_fd_get_err);
	TEST(test_step_get_spike);
	TEST(test_step_get_hot_exceeded);
	TEST(test_step_get_hightemp);
	TEST(test_step_get_small_rise);
	TEST(test_step_get_rampdown_sharp);
	TEST(test_step_get_rampdown_gentle);
	TEST(test_step_get_rampdown_boundary);
	TEST(test_step_get_edge_equal);
	TEST(test_read_line_basic);
	TEST(test_read_line_no_newline);
	TEST(test_read_line_empty);
	TEST(test_read_line_bad_fd);
	TEST(test_read_line_partial);
	TEST(test_read_line_at_rewind);
	TEST(test_read_line_at_negative_bad_fd);
	TEST(test_write_full_big);
	TEST(test_write_full_partial);
	TEST(test_write_full_bad_fd);
	TEST(test_pwrite_full);
	TEST(test_pwrite_full_edge_zero);
	TEST(test_pwrite_full_bad_fd);
	TEST(test_temp_fd_get_short_data);
	TEST(test_temp_fd_get_empty);
	TEST(test_read_line_cap_zero);
	TEST(test_read_line_cap_one);
	TEST(test_read_line_eintr);
	TEST(test_read_line_at_cap_zero);
	TEST(test_read_line_at_offset_unchanged);
	TEST(test_read_line_at_eintr);
	TEST(test_write_full_zero);
	TEST(test_write_full_eintr);
	TEST(test_write_full_zero_return);
	TEST(test_pwrite_full_offset_unchanged);
	TEST(test_pwrite_full_eintr);
	TEST(test_pwrite_full_zero_return);
	TEST(test_step_get_equal_nonzero_hot);
	TEST(test_u_stpcpy_len_basic);
	TEST(test_u_stpcpy_len_zero);
	TEST(test_path_sysfs_resolve_existing);
	TEST(test_path_sysfs_resolve_non_sysfs);
	TEST(test_path_sysfs_resolve_glob);
	TEST(test_path_sysfs_resolve_glob_nomatch);
	TEST(test_path_sysfs_resolve_glob_error);
	TEST(test_temp_sysfs_max_valid);
	TEST(test_temp_sysfs_max_all_fail);
	TEST(test_temp_sysfs_max_partial);
	TEST(test_temp_max_valid);
	TEST(test_temp_max_all_fail);
	TEST(test_temp_max_partial);
	TEST(test_gets_len_valid);
	TEST(test_gets_len_missing);
	TEST(test_gets_len_empty);
	TEST(test_gets_len_truncated);
	TEST(test_fanspeed_get_valid);
	TEST(test_fanspeed_get_missing);
	TEST(test_fanspeed_max_valid);
	TEST(test_fanspeed_max_fail_child);
	TEST(test_puts_len_create);
	TEST(test_puts_len_missing_dir);
	TEST(test_puts_len_devfull);
	TEST(test_puts_len_zero);
	TEST(test_putchar_valid);
	TEST(test_putchar_fail);
	TEST(test_speeds_set_all);
	TEST(test_speeds_set_bounds);
	TEST(test_speeds_set_offset_unchanged);
	TEST(test_speeds_set_fail_child);
	TEST(test_mode_setup_medium);
	TEST(test_mode_setup_high);
	TEST(test_mode_setup_second_instance);
	TEST(test_mode_cleanup);
	TEST(test_cleanup_all_valid);
	TEST(test_cleanup_invalid_fds);
	TEST(test_cleanup_mixed_fds);
	TEST(test_exit_abort_restores_auto);
	TEST(test_sig_handler_sets_flag);
	TEST(test_sig_setup_installs);
	TEST(test_sig_setup_failure);
	TEST(test_paths_sysfs_resolve_unchanged);
	TEST(test_paths_sysfs_resolve_global_update);
	TEST(test_paths_sysfs_resolve_failure);
	TEST(test_fans_enable_valid);
	TEST(test_fans_enable_failure);
	TEST(test_init_retry_success);
	TEST(test_init_retry_failure);
	TEST(test_speed_get_curve);
	TEST(test_temp_write_format);
	TEST(test_temp_write_truncate_on_size_change);
	TEST(test_temp_write_no_truncate_same_size);
	TEST(test_temp_write_failure);
	TEST(test_temp_cpu_init);
	TEST(test_temp_cpu_init_failure);
	TEST(test_mainloop_one_iteration);
	TEST(test_mainloop_equal_speed);
	TEST(test_mainloop_bad_ramp);
	TEST(test_inits);
	TEST(test_cfan_main_help);
	TEST(test_cfan_main_invalid);
	TEST(test_cfan_main_medium);
	TEST(test_cfan_main_high);
	TEST(test_print_table_markers);
	TEST(test_print_table_zero_table);
	TEST(test_find_curve_selection);
	TEST(test_find_curve_missing);
	TEST(test_cfan_print_main);
	TEST(test_curve_points_and_macro);
	TEST(test_curve_interpolate_points_med);
	TEST(test_curve_interpolate_empty);
	TEST(test_curve_interpolate_single);
	TEST(test_curve_interpolate_duplicate_x);
	TEST(test_curve_interpolate_clamp);
	TEST(test_nv_die_graceful_macro);
	TEST(test_use_nvml_temperature_v_flag);
	TEST(test_nv_nvmlDeviceGetTemperature);
	TEST(test_nv_nvmlDeviceGetTemperature_failure);
	TEST(test_nv_init);
	TEST(test_nv_init_failures);
	TEST(test_nv_cleanup);
	TEST(test_nv_temp_gpu_get_max);
	TEST(test_nv_temp_gpu_get_max_failure);
	TEST(test_integration_sysfs_curve_pwm);
	TEST(test_integration_signal_cleanup);
	printf("\nResult: %u/%u passed.\n", tests_run - tests_failed, tests_run);
	return tests_failed ? 1 : 0;
}
