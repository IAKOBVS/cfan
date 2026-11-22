#include "config.h"
#include "util.h"
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <assert.h>
#include <string.h>

#define table_len sizeof(c_table_temptospeed_med) 
#define FAN_CURVE_MEDIUM c_table_temptospeed_med
#define FAN_CURVE_HIGH c_table_temptospeed_high

void
print_table(const unsigned char *table)
{
	for (unsigned int i = 0; i < table_len; ++i) {
		const char *space;
		if (i <= 9)
			space = "  ";
		else if (i <= 99)
			space = " ";
		else
			space = "";
		printf("%s%dc ", space, i);
		for (unsigned int j = 0; j <= 100; ++j) {
			const char *c;
			if (j == (unsigned int)(table[i] / 2.55)) {
				c = "x";
				printf("%s ", c);
				printf("%d%%", j);
				if (j <= 9)
					j += 3;
				else if (j <= 99)
					j += 4;
				else
					j += 5;
			} else {
				c = "-";
				printf("%s", c);
			}
		}
		putchar('\n');
	}
	printf("%s", "     ");
	for (unsigned int i = 0; i <= 100; ++i) {
		if (i % 5 == 0) {
			const char *space;
			if (i <= 9)
				space = "   ";
			else if (i <= 99)
				space = "  ";
			else
				space = " ";
			printf("%d%s ", i, space);
			if (i <= 9)
				i += 3;
			else if (i <= 99)
				i += 4;
			else
				i += 5;
		}
	}
	putchar('\n');
}

const unsigned char *find_curve()
{
	int fd = open(CFAN_PATH "/" CFAN_FILE_CURVE, O_RDONLY);
	assert(fd != -1);
	char curve[4096] = "";
	ssize_t read_sz = c_read_line(fd, curve, sizeof(curve));
	if (unlikely(read_sz == -1))
		assert(0);
	assert(close(fd) != -1);
	const unsigned char *table = FAN_CURVE_DEFAULT;
	if (!strcmp(curve, "medium"))
		table = FAN_CURVE_MEDIUM;
	else if (!strcmp(curve, "high"))
		table = FAN_CURVE_HIGH;
	return table;
}

int
main()
{
	print_table(find_curve());
	return 0;
}
