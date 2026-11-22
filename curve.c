#include <stdlib.h>

#define TO_PWM(x) (int)((x) * 255 / 10)

int *points_med[] = {
    (int[]){45, TO_PWM(20)},
    (int[]){60, TO_PWM(50)},
    (int[]){70, TO_PWM(70)},
    (int[]){82, TO_PWM(100)},
    NULL
};

void
curve_interpolate(unsigned char *table, int table_size, int *points[])
{
	int count = 0;
	while (points[count] != NULL)
		count++;

	if (count == 0) {
		for (int t = 0; t < table_size; t++)
			table[t] = 0;
		return;
	}

	for (int t = 0; t < table_size; t++) {
		if (t <= points[0][0]) {
			table[t] = (unsigned char)points[0][1];
			continue;
		}
		if (t >= points[count - 1][0]) {
			table[t] = (unsigned char)points[count - 1][1];
			continue;
		}

		int i = 0;
		while (i < count - 1 && points[i + 1][0] < t)
			i++;

		int t0 = points[i][0];
		int t1 = points[i + 1][0];
		int s0 = points[i][1];
		int s1 = points[i + 1][1];

		if (t1 == t0) {
			table[t] = (unsigned char)s0;
			continue;
		}

		int speed = s0 + (s1 - s0) * (t - t0) / (t1 - t0);

		if (speed < 0)
			speed = 0;
		if (speed > 255)
			speed = 255;

		table[t] = (unsigned char)speed;
	}
}
