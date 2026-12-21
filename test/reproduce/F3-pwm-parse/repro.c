/* F3: c_atou_le3 assumes 1-3 decimal digits; c_fanspeed_get passes the raw
 * line length and does not validate digits.
 * This mirrors c_gets_len (open + c_read_line) + c_fanspeed_get's call to
 * c_atou_le3 without pulling in cfan.c.
 * Standalone repro; not part of the default suite.
 * Build: cc -std=gnu11 -Wall -Wextra -I<repo> repro.c -o /tmp/opencode/cfan-repro/f3
 */
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "util.h"

static unsigned int
parse_fanspeed(const char *path)
{
	char buf[8];
	unsigned int len = sizeof(buf);
	int fd = open(path, O_RDONLY);
	if (fd == -1)
		return (unsigned int)-1;
	ssize_t n = c_read_line(fd, buf, len);
	close(fd);
	if (n <= 0)
		return (unsigned int)-1;
	printf("  line=\"%s\" len=%d -> ", buf, (int)n);
	return c_atou_le3(buf, (int)n);
}

int
main(void)
{
	static const char *const lines[] = {"1234\n", "abc\n", "-1\n"};
	static const char *const paths[] = {
	    "/tmp/opencode/cfan-repro/pwm-1234",
	    "/tmp/opencode/cfan-repro/pwm-abc",
	    "/tmp/opencode/cfan-repro/pwm-neg1",
	};
	for (unsigned int i = 0; i < 3; ++i) {
		int fd = open(paths[i], O_WRONLY | O_CREAT | O_TRUNC, 0644);
		if (fd == -1) {
			perror("open");
			return 1;
		}
		(void)write(fd, lines[i], strlen(lines[i]));
		close(fd);
		unsigned int v = parse_fanspeed(paths[i]);
		printf("c_fanspeed_get-equivalent = %u (0x%08x)\n", v, v);
	}
	return 0;
}
