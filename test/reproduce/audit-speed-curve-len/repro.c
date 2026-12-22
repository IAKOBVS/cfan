/*
 * Audit repro: c_speed_get() clamps the temperature to
 * LEN(c_table_temptospeed_med) instead of the length of the *active* curve
 * (temptospeed can point at c_table_temptospeed_high, or any user-configured
 * table). With a shorter active table this indexes out of bounds.
 *
 * The active curve is placed at the end of a mapped page followed by a
 * PROT_NONE guard page, so the out-of-bounds read faults deterministically.
 *
 * Build (requires the test overlay produced by `python3 build.py test`):
 *   cc -std=gnu11 -Wall -Wextra -I /tmp/opencode/cfan-test-overlay -I lib \
 *      test/reproduce/audit-speed-curve-len/repro.c \
 *      -o /tmp/opencode/cfan-audit/speed-curve-len
 *
 * Before the fix: killed by SIGSEGV (139) = bug reproduced.
 * After the fix: exit 0, temp clamps to the one-entry active curve.
 */
#define main cfan_main
#include "cfan.c"
#undef main

#include <stdio.h>
#include <sys/mman.h>

int
main(void)
{
	long page = sysconf(_SC_PAGESIZE);
	unsigned char *map = mmap(NULL, (size_t)page * 2,
	                          PROT_READ | PROT_WRITE,
	                          MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (map == MAP_FAILED)
		return 2;
	if (mprotect(map + page, (size_t)page, PROT_NONE) == -1)
		return 2;
	/* One-entry active curve, last byte before the guard page. */
	unsigned char *curve = map + page - 1;
	curve[0] = 42;
	temptospeed = curve;
	temptospeed_len = 1;
	/* The clamp must use the active curve's length, so 119 becomes index 0. */
	unsigned int speed = c_speed_get(119);
	printf("temp=119 -> speed=%u (expected 42)\n", speed);
	return speed == 42 ? 0 : 1;
}
