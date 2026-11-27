#include <stdlib.h>

/**
 * @brief TO_PWM: scale a curve tick by 25.5 with integer truncation.
 *
 * Multiplies x by 255 and divides by 10. points_med passes values up to 100,
 * so the resulting int exceeds 255 and wraps when stored in unsigned char.
 *
 * @param x Curve tick value.
 * @return int Scaled value (x * 255 / 10), possibly above 255.
 * @pre x is small enough that the multiplication does not overflow int.
 * @post No side effects.
 * @note Pure arithmetic macro; repeated evaluation of x is intentional.
 * @anchor spec_TO_PWM
 */
#define TO_PWM(x) (int)((x) * 255 / 10)

/**
 * @brief points_med: default interpolation points for the medium curve.
 *
 * Each non-NULL entry is a pair of temperature (degrees C) and PWM value,
 * terminated by NULL.
 *
 * @note Static table consumed by curve_interpolate; tests may copy but not mutate it.
 * @anchor spec_points_med
 */
int *points_med[] = {
    (int[]){45, TO_PWM(20)},
    (int[]){60, TO_PWM(50)},
    (int[]){70, TO_PWM(70)},
    (int[]){82, TO_PWM(100)},
    NULL
};

/**
 * @brief curve_interpolate: fill a PWM curve table from interpolation points.
 *
 * Applies the first point below the lower bound, the last point above the
 * upper bound, and linear interpolation between adjacent points; clamps
 * computed speeds to 0-255.
 *
 * @param unsigned char *table Output table of table_size entries.
 * @param int table_size Number of entries to write.
 * @param int *points[] NULL-terminated array of temperature/PWM pairs.
 *
 * @pre table holds at least table_size bytes; points is NULL-terminated.
 * @return void No value is returned.
 * @post Every table entry is assigned a clamped 8-bit PWM value.
 * @note An empty point list produces an all-zero table; duplicate
 *   temperatures are handled without division by zero.
 * @anchor spec_curve_interpolate
 */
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
