/*
 * Audit repro: c_cleanup() called before c_init() treats the zero-initialised
 * static fd arrays as valid descriptors. It pwrite()s the default fan speed to
 * fd 0 (stdin) and then close()s fd 0 once per table entry.
 *
 * Build (requires the test overlay produced by `python3 build.py test`):
 *   cc -std=gnu11 -Wall -Wextra -I /tmp/opencode/cfan-test-overlay -I lib \
 *      test/reproduce/audit-fd0-preinit/repro.c \
 *      -o /tmp/opencode/cfan-audit/fd0-preinit
 *
 * main() now installs the -1 sentinels before c_mode_setup, so the repro
 * performs the same reset and checks that c_cleanup leaves stdin alone.
 *
 * Exit status: 0 = fixed (stdin still open), 1 = bug reproduced (stdin closed).
 */
#define main cfan_main
#include "cfan.c"
#undef main

#include <stdio.h>
#include <string.h>

int
main(void)
{
	int devnull = open("/dev/null", O_RDONLY);
	if (devnull == -1)
		return 2;
	if (devnull != STDIN_FILENO) {
		if (dup2(devnull, STDIN_FILENO) == -1)
			return 2;
		close(devnull);
	}
	static char dir[] = "/tmp/opencode/cfan-audit-fd0-XXXXXX";
	if (mkdtemp(dir) == NULL)
		return 2;
	static char paths[LEN(c_table_fans_enable)][256];
	for (unsigned int i = 0; i < LEN(c_table_fans_enable); ++i) {
		snprintf(paths[i], sizeof(paths[i]), "%s/pwm%u_enable", dir, i);
		int fd = open(paths[i], O_WRONLY | O_CREAT, 0600);
		if (fd == -1)
			return 2;
		close(fd);
		c_table_fans_enable[i] = paths[i];
	}
	/* Same reset main() performs before c_mode_setup. */
	c_fds_reset();
	fprintf(stderr, "pre-init fd arrays: fan[0]=%d temp[0]=%d\n",
	        c_fan_fds[0], c_temp_fds[0]);
	int before = fcntl(STDIN_FILENO, F_GETFD);
	c_cleanup();
	int after = fcntl(STDIN_FILENO, F_GETFD);
	int after_errno = errno;
	fprintf(stderr, "stdin F_GETFD: before=%d after=%d (errno=%d: %s)\n",
	        before, after, after_errno, strerror(after_errno));
	return after == -1 ? 1 : 0;
}
