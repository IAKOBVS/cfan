/* F4: c_temp_fd_get unconditionally strips the last three characters,
 * assuming a "millidegrees" suffix of "000". Negative and short values break.
 * Standalone repro; not part of the default suite.
 * Build: cc -std=gnu11 -Wall -Wextra -I<repo> repro.c -o /tmp/opencode/cfan-repro/f4
 */
#include <stdio.h>
#include <string.h>

#include "temp.h"

static void
check(const char *text)
{
	FILE *f = tmpfile();
	if (f == NULL) {
		perror("tmpfile");
		return;
	}
	(void)fwrite(text, 1, strlen(text), f);
	(void)fflush(f);
	unsigned int v = c_temp_fd_get(fileno(f));
	printf("%-8s -> %u (0x%08x)\n", text, v, v);
	fclose(f);
}

int
main(void)
{
	puts("expected: millidegrees/1000 as a temperature in degrees C");
	puts("          \"-5000\" -> -5 (or a sentinel), \"5500\" -> 5, \"55000\" -> 55");
	check("-5000\n");
	check("5500\n");
	check("55000\n");
	return 0;
}
