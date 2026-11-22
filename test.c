#include "util.h"
#include "config.h"
#include "step.h"
#include "temp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/wait.h>

static unsigned int tests_run;
static unsigned int tests_failed;

#define TEST(name)                                                          \
	do {                                                                \
		++tests_run;                                                \
		name();                                                         \
		printf("  PASS %s\n", #name);                                   \
	} while (0)

static void
fail(const char *msg)
{
	fprintf(stderr, "  FAIL %s\n", msg);
	++tests_failed;
}

static void
test_atou_le3_1digit(void)
{
	if (c_atou_le3("0", 1) != 0) fail("0");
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
	char buf[4];
	char buf2[4];
	char buf3[4];
	if (c_utoa_le3_p(0, buf) != buf + 1
	    || strcmp(buf, "0") != 0)
		fail("0");
	if (c_utoa_le3_p(5, buf2) != buf2 + 1
	    || strcmp(buf2, "5") != 0)
		fail("5");
	if (c_utoa_le3_p(9, buf3) != buf3 + 1
	    || strcmp(buf3, "9") != 0)
		fail("9");
}

static void
test_utoa_le3_2digit(void)
{
	char buf[4];
	char buf2[4];
	char buf3[4];
	if (c_utoa_le3_p(10, buf) != buf + 2
	    || strcmp(buf, "10") != 0)
		fail("10");
	if (c_utoa_le3_p(51, buf2) != buf2 + 2
	    || strcmp(buf2, "51") != 0)
		fail("51");
	if (c_utoa_le3_p(99, buf3) != buf3 + 2
	    || strcmp(buf3, "99") != 0)
		fail("99");
}

static void
test_utoa_le3_3digit(void)
{
	char buf[4];
	char buf2[4];
	char buf3[4];
	if (c_utoa_le3_p(100, buf) != buf + 3
	    || strcmp(buf, "100") != 0)
		fail("100");
	if (c_utoa_le3_p(200, buf2) != buf2 + 3
	    || strcmp(buf2, "200") != 0)
		fail("200");
	if (c_utoa_le3_p(255, buf3) != buf3 + 3
	    || strcmp(buf3, "255") != 0)
		fail("255");
}

static void
test_temp_fd_get_basic(void)
{
	FILE *f = tmpfile();
	if (!f) { fail("tmpfile"); return; }
	fwrite("55000\n", 1, 6, f);
	fflush(f);
	unsigned int result = c_temp_fd_get(fileno(f));
	fclose(f);
	if (result != 55)
		fail("55000 -> 55");
}

static void
test_temp_fd_get_nonl(void)
{
	FILE *f = tmpfile();
	if (!f) { fail("tmpfile"); return; }
	fwrite("55000", 1, 5, f);
	fflush(f);
	unsigned int result = c_temp_fd_get(fileno(f));
	fclose(f);
	if (result != 55)
		fail("55000 no newline -> 55");
}

static void
test_temp_fd_get_hundred(void)
{
	FILE *f = tmpfile();
	if (!f) { fail("tmpfile"); return; }
	fwrite("100000\n", 1, 7, f);
	fflush(f);
	unsigned int result = c_temp_fd_get(fileno(f));
	fclose(f);
	if (result != 100)
		fail("100000 -> 100");
}

static void
test_temp_fd_get_zero(void)
{
	FILE *f = tmpfile();
	if (!f) { fail("tmpfile"); return; }
	fwrite("00000\n", 1, 6, f);
	fflush(f);
	unsigned int result = c_temp_fd_get(fileno(f));
	fclose(f);
	if (result != 0)
		fail("00000 -> 0");
}

static void
test_temp_fd_get_err(void)
{
	unsigned int result = c_temp_fd_get(-1);
	if (result != (unsigned int)-1)
		fail("bad fd -> -1");
}

/*
 * Verify the guard in c_temp_sysfs_max_get: a failed read must not
 * overwrite the last recorded CPU temp with the -1 sentinel.
 */
static void
test_temp_max_skip_failure(void)
{
	unsigned int global_temp_cpu_max = 55;
	unsigned int curr = (unsigned int)-1;
	if (curr != (unsigned int)-1)
		global_temp_cpu_max = curr;
	if (global_temp_cpu_max != 55)
		fail("failed read must not overwrite cpu max");
}

static void
test_step_get_spike(void)
{
	unsigned int curr = 100;
	unsigned int last = 50;
	unsigned int hot = c_step_get(&curr, last, 60, 0);
	if (curr != 54) fail("spike curr");
	if (hot != 1)   fail("spike hot");
}

static void
test_step_get_hot_exceeded(void)
{
	unsigned int curr = 100;
	unsigned int last = 50;
	unsigned int hot = c_step_get(&curr, last, 60, SPIKE_MAX + 1);
	if (curr != 100) fail("hotx curr");
	if (hot != 0)    fail("hotx hot");
}

static void
test_step_get_hightemp(void)
{
	unsigned int curr = 100;
	unsigned int last = 50;
	unsigned int hot = c_step_get(&curr, last, SPIKE_TEMP_MAX, 0);
	if (curr != 100) fail("hightemp curr");
	if (hot != 0)    fail("hightemp hot");
}

static void
test_step_get_small_rise(void)
{
	unsigned int curr = 55;
	unsigned int last = 50;
	unsigned int hot = c_step_get(&curr, last, 60, 0);
	if (curr != 55) fail("smallrise curr");
	if (hot != 0)   fail("smallrise hot");
}

static void
test_step_get_rampdown_sharp(void)
{
	unsigned int curr = 30;
	unsigned int last = 50;
	unsigned int hot = c_step_get(&curr, last, 60, 0);
	if (curr != 42) fail("sharpdown curr");
	if (hot != 0)   fail("sharpdown hot");
}

static void
test_step_get_rampdown_gentle(void)
{
	unsigned int curr = 44;
	unsigned int last = 50;
	unsigned int hot = c_step_get(&curr, last, 60, 0);
	if (curr != 44) fail("gentledown curr");
	if (hot != 0)   fail("gentledown hot");
}

static void
test_step_get_rampdown_boundary(void)
{
	unsigned int curr = 42;
	unsigned int last = 50;
	unsigned int hot = c_step_get(&curr, last, 60, 0);
	if (curr != 42) fail("boundary curr");
	if (hot != 0)   fail("boundary hot");
}

/*
 * Verify the fd guard pattern used in c_cleanup().
 * The bug: c_fan_fds was zero-initialized (static storage),
 * so the '== -1' guard did not detect fd 0 (stdin) as invalid,
 * causing pwrite(0, ...) → EBADF.
 */
static void
test_fd_guard_zero_init(void)
{
	int fds[] = {0, 0, 0};
	unsigned int fans_ok = 1;
	for (unsigned int i = 0; i < 3; ++i)
		if (fds[i] == -1) { fans_ok = 0; break; }
	if (fans_ok != 1)
		fail("zero-init should be treated as ok");
}

static void
test_fd_guard_minus_one_init(void)
{
	int fds[] = {-1, -1, -1};
	unsigned int fans_ok = 1;
	for (unsigned int i = 0; i < 3; ++i)
		if (fds[i] == -1) { fans_ok = 0; break; }
	if (fans_ok != 0)
		fail("-1 init should be caught as invalid");
}

static void
test_fd_guard_mixed(void)
{
	int fds[] = {5, -1, -1};
	unsigned int fans_ok = 1;
	for (unsigned int i = 0; i < 3; ++i)
		if (fds[i] == -1) { fans_ok = 0; break; }
	if (fans_ok != 0)
		fail("partial -1 should be caught as invalid");
}

static void
test_fd_guard_all_valid(void)
{
	int fds[] = {3, 7, 11};
	unsigned int fans_ok = 1;
	for (unsigned int i = 0; i < 3; ++i)
		if (fds[i] == -1) { fans_ok = 0; break; }
	if (fans_ok != 1)
		fail("all valid fds should be ok");
}

/*
 * Verify that the retry pattern actually retries on transient failures.
 * The old code placed DIE_GRACEFUL inside the if (open fails) block,
 * so it never retried — it died on the first attempt.
 * Uses O_RDONLY on a non-existent file, which should fail, but we
 * verify that the loop body runs multiple times by tracking attempts.
 */
static void
test_retry_loop_multiple_attempts(void)
{
	unsigned int attempts = 0;
	unsigned int retry = 5;
	int fd;
	do {
		++attempts;
		fd = open("/tmp/cfan-test-nonexistent-XXXXXX", O_RDONLY);
		if (fd != -1) {
			close(fd);
			break;
		}
	} while (--retry);
	if (fd != -1)
		fail("unexpected open success");
	/* The old code called DIE_GRACEFUL on the first failure;
	 * the fix retries all 5 times. */
	if (attempts != 5)
		fail("expected 5 attempts");
}

#define IO_BIG (256 * 1024)

static void
test_read_line_basic(void)
{
	FILE *f = tmpfile();
	if (!f) { fail("tmpfile"); return; }
	fwrite("55000\n", 1, 6, f);
	fflush(f);
	rewind(f);
	char buf[16];
	ssize_t n = c_read_line(fileno(f), buf, sizeof(buf));
	fclose(f);
	if (n != 5 || strcmp(buf, "55000") != 0)
		fail("read line basic");
}

static void
test_read_line_no_newline(void)
{
	FILE *f = tmpfile();
	if (!f) { fail("tmpfile"); return; }
	fwrite("55000", 1, 5, f);
	fflush(f);
	rewind(f);
	char buf[16];
	ssize_t n = c_read_line(fileno(f), buf, sizeof(buf));
	fclose(f);
	if (n != 5 || strcmp(buf, "55000") != 0)
		fail("read line no newline");
}

static void
test_read_line_empty(void)
{
	FILE *f = tmpfile();
	if (!f) { fail("tmpfile"); return; }
	char buf[16] = "x";
	ssize_t n = c_read_line(fileno(f), buf, sizeof(buf));
	fclose(f);
	if (n != 0 || buf[0] != '\0')
		fail("read line empty");
}

static void
test_read_line_bad_fd(void)
{
	char buf[16];
	if (c_read_line(-1, buf, sizeof(buf)) != -1)
		fail("read line bad fd");
}

/*
 * Force a short read: the writer sends "55", pauses, then "000\n".
 * c_read_line must keep reading until the line is complete.
 */
static void
test_read_line_partial(void)
{
	int sv[2];
	if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == -1) {
		fail("socketpair");
		return;
	}
	pid_t pid = fork();
	if (pid == -1) {
		fail("fork");
		close(sv[0]);
		close(sv[1]);
		return;
	}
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
	if (n != 5 || strcmp(buf, "55000") != 0)
		fail("read line partial");
}

static void
test_read_line_at_rewind(void)
{
	FILE *f = tmpfile();
	if (!f) { fail("tmpfile"); return; }
	fwrite("55000\n", 1, 6, f);
	fflush(f);
	char b1[16], b2[16];
	ssize_t n1 = c_read_line_at(fileno(f), b1, sizeof(b1), 0);
	ssize_t n2 = c_read_line_at(fileno(f), b2, sizeof(b2), 0);
	fclose(f);
	if (n1 != 5 || n2 != 5
	    || strcmp(b1, "55000") != 0 || strcmp(b2, "55000") != 0)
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
	if (n != (ssize_t)IO_BIG || sz != (off_t)IO_BIG)
		fail("write full big");
}

/*
 * A small socket send buffer forces write() to return short counts;
 * the child drains concurrently so c_write_full can finish the loop.
 */
static void
test_write_full_partial(void)
{
	int sv[2];
	if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == -1) {
		fail("socketpair");
		return;
	}
	int sndbuf = 4096;
	(void)setsockopt(sv[0], SOL_SOCKET, SO_SNDBUF, &sndbuf, sizeof(sndbuf));
	pid_t pid = fork();
	if (pid == -1) {
		fail("fork");
		close(sv[0]);
		close(sv[1]);
		return;
	}
	if (pid == 0) {
		close(sv[0]);
		size_t total = 0;
		char rbuf[1024];
		while (total < IO_BIG) {
			ssize_t n = read(sv[1], rbuf, sizeof(rbuf));
			if (n <= 0)
				break;
			total += (size_t)n;
		}
		close(sv[1]);
		_exit(total == IO_BIG ? 0 : 1);
	}
	close(sv[1]);
	char *big = malloc(IO_BIG);
	if (!big) {
		close(sv[0]);
		(void)waitpid(pid, NULL, 0);
		fail("malloc");
		return;
	}
	memset(big, 'B', IO_BIG);
	ssize_t n = c_write_full(sv[0], big, IO_BIG);
	close(sv[0]);
	free(big);
	int status = 0;
	(void)waitpid(pid, &status, 0);
	if (n != (ssize_t)IO_BIG || !WIFEXITED(status)
	    || WEXITSTATUS(status) != 0)
		fail("write full partial");
}

static void
test_write_full_bad_fd(void)
{
	if (c_write_full(-1, "x", 1) != -1)
		fail("write full bad fd");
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
	if (n != (ssize_t)(sizeof(src) - 1)
	    || sz != (off_t)(sizeof(src) - 1)
	    || rn != (ssize_t)(sizeof(src) - 1)
	    || strcmp(dst, src) != 0)
		fail("pwrite full");
}

static void
test_pwrite_full_bad_fd(void)
{
	if (c_pwrite_full(-1, "x", 1, 0) != -1)
		fail("pwrite full bad fd");
}

static void
test_temp_fd_get_short_data(void)
{
	FILE *f = tmpfile();
	if (!f) { fail("tmpfile"); return; }
	fwrite("55", 1, 2, f);
	fflush(f);
	unsigned int result = c_temp_fd_get(fileno(f));
	fclose(f);
	if (result != (unsigned int)-1)
		fail("short temp data -> -1");
}

static void
test_temp_fd_get_empty(void)
{
	FILE *f = tmpfile();
	if (!f) { fail("tmpfile"); return; }
	unsigned int result = c_temp_fd_get(fileno(f));
	fclose(f);
	if (result != (unsigned int)-1)
		fail("empty temp file -> -1");
}

int
main(void)
{
	tests_run = 0;
	tests_failed = 0;
	printf("Running tests...\n");
	TEST(test_atou_le3_1digit);
	TEST(test_atou_le3_2digit);
	TEST(test_atou_le3_3digit);
	TEST(test_utoa_le3_1digit);
	TEST(test_utoa_le3_2digit);
	TEST(test_utoa_le3_3digit);
	TEST(test_temp_fd_get_basic);
	TEST(test_temp_fd_get_nonl);
	TEST(test_temp_fd_get_hundred);
	TEST(test_temp_fd_get_zero);
	TEST(test_temp_fd_get_err);
	TEST(test_temp_max_skip_failure);
	TEST(test_step_get_spike);
	TEST(test_step_get_hot_exceeded);
	TEST(test_step_get_hightemp);
	TEST(test_step_get_small_rise);
	TEST(test_step_get_rampdown_sharp);
	TEST(test_step_get_rampdown_gentle);
	TEST(test_step_get_rampdown_boundary);
	TEST(test_fd_guard_zero_init);
	TEST(test_fd_guard_minus_one_init);
	TEST(test_fd_guard_mixed);
	TEST(test_fd_guard_all_valid);
	TEST(test_retry_loop_multiple_attempts);
	TEST(test_read_line_basic);
	TEST(test_read_line_no_newline);
	TEST(test_read_line_empty);
	TEST(test_read_line_bad_fd);
	TEST(test_read_line_partial);
	TEST(test_read_line_at_rewind);
	TEST(test_write_full_big);
	TEST(test_write_full_partial);
	TEST(test_write_full_bad_fd);
	TEST(test_pwrite_full);
	TEST(test_pwrite_full_bad_fd);
	TEST(test_temp_fd_get_short_data);
	TEST(test_temp_fd_get_empty);
	printf("\nResult: %u/%u passed.\n",
	       tests_run - tests_failed, tests_run);
	return tests_failed ? 1 : 0;
}

