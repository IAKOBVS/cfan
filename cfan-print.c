#include "config.h"
#include "macros.h"
#include "util.h"
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>

/**
 * @brief table_len: number of entries printed from a curve table.
 * @brief FAN_CURVE_MEDIUM: medium curve table alias.
 * @brief FAN_CURVE_HIGH: high curve table alias.
 * @note Compile-time aliases for the configured curve tables.
 * @anchor spec_cfan_print_macros
 */
#define table_len sizeof(c_table_temptospeed_med) 
#define FAN_CURVE_MEDIUM c_table_temptospeed_med
#define FAN_CURVE_HIGH c_table_temptospeed_high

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
 *   Reads filesystem; may abort on contract failures.
 * @par Threading and Reentrancy:
 *   Reentrant aside from filesystem/global errno; returns static pointer.
 *
 * @note Uses c_read_line and closes the file descriptor before returning.
 * @anchor spec_find_curve_cfan_print
 */
const unsigned char *find_curve()
{
	int fd = open(CFAN_PATH "/" CFAN_FILE_CURVE, O_RDONLY);
	if (unlikely(fd == -1)) {
		fprintf(stderr, "cfan-print: can't open %s: %s.\n", CFAN_PATH "/" CFAN_FILE_CURVE, strerror(errno));
		exit(EXIT_FAILURE);
	}
	char curve[4096] = "";
	ssize_t read_sz = c_read_line(fd, curve, sizeof(curve));
	if (unlikely(read_sz == -1)) {
		fprintf(stderr, "cfan-print: can't read %s.\n", CFAN_PATH "/" CFAN_FILE_CURVE);
		(void)close(fd);
		exit(EXIT_FAILURE);
	}
	if (unlikely(close(fd) == -1)) {
		fprintf(stderr, "cfan-print: can't close %s.\n", CFAN_PATH "/" CFAN_FILE_CURVE);
		exit(EXIT_FAILURE);
	}
	const unsigned char *table = FAN_CURVE_DEFAULT;
	if (!strcmp(curve, "medium"))
		table = FAN_CURVE_MEDIUM;
	else if (!strcmp(curve, "high"))
		table = FAN_CURVE_HIGH;
	return table;
}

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
int
main()
{
	print_table(find_curve());
	return 0;
}
