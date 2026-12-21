/* F8: TO_PWM divides by 10 instead of 100, so percent ticks produce values
 * above 255; curve_interpolate then truncates them into unsigned char.
 * Standalone repro; not part of the default suite.
 * Build: cc -std=gnu11 -Wall -Wextra -I<repo> repro.c -o /tmp/opencode/cfan-repro/f8
 */
#include <stdio.h>

#include "curve.c"

int
main(void)
{
	unsigned char table[256];

	printf("TO_PWM(20)  = %d (x*255/10)\n", TO_PWM(20));
	printf("TO_PWM(100) = %d\n", TO_PWM(100));
	printf("points_med[0][1] = %d (stored as int)\n", points_med[0][1]);

	curve_interpolate(table, (int)sizeof(table), points_med);
	printf("curve_interpolate table[45] = %u (unsigned char of %d)\n",
	       table[45], points_med[0][1]);
	printf("table[44]=%u table[46]=%u\n", table[44], table[46]);
	printf("expected: TO_PWM(20) == 51 (20*255/100), table[45] == 51\n");
	return 0;
}
