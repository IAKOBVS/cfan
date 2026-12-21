/* F2: unsigned underflow in c_step_get when last_speed < STEPDOWN_MAX.
 * Standalone repro; not part of the default suite.
 * Build: cc -std=gnu11 -Wall -Wextra -I<repo> repro.c -o /tmp/opencode/cfan-repro/f2
 */
#include <stdio.h>

#include "step.h"

int
main(void)
{
	unsigned int curr = 2;
	unsigned int last = 3;
	unsigned int hot = c_step_get(&curr, last, 60, 0);

	printf("STEPDOWN_MAX=%d\n", STEPDOWN_MAX);
	printf("input:  curr_speed=2 last_speed=3 temp=60 hot_secs=0\n");
	printf("output: curr_speed=%u hot=%u\n", curr, hot);
	printf("expected: curr_speed <= 255 (ramp-down floor)\n");
	printf("actual:   %s\n", curr <= 255 ? "in range" : "UNDERFLOW (last_speed - STEPDOWN_MAX wrapped)");
	return 0;
}
