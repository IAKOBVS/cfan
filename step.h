#ifndef STEP_H
#define STEP_H 1

#include "config.h"
#include "macros.h"

/* Spike step speed change per update (0-255). */
/**
 * @brief STEPUP_SPIKE: maximum speed increase per update during a short spike.
 * @note Applied by c_step_get when the spike hysteresis is active.
 * @anchor spec_STEPUP_SPIKE
 */
#define STEPUP_SPIKE 4

/**
 * @brief c_step_get: compute ramped fan speed and hot-seconds hysteresis state.
 *
 * Limits upward spikes during short hot intervals below SPIKE_TEMP_MAX and always
 * limits downward changes to STEPDOWN_MAX.
 *
 * @pre curr_speed is non-NULL; speed values are in 0-255 domain.
 * @param unsigned int *curr_speed In/out desired speed; adjusted to ramped speed.
 * @param unsigned int last_speed Previously applied speed.
 * @param unsigned int temp Current temperature in degrees C.
 * @param unsigned int hot_secs Current hot-seconds counter.
 *
 * @return unsigned int Updated hot-seconds counter.
 * @post *curr_speed contains ramp-limited speed; return value is 0 or hot_secs+1 on spike hold.
 * @par Side Effects:
 *   May write debug logs; mutates *curr_speed.
 * @par Threading and Reentrancy:
 *   Reentrant; no shared mutable state.
 *
 * @note Prevents rapid fan oscillation on short browser/load spikes.
 * @anchor spec_c_step_get
 */
static ATTR_INLINE unsigned int
c_step_get(unsigned int *curr_speed, unsigned int last_speed, unsigned int temp, unsigned int hot_secs)
{
	unsigned int hot = 0;
	if (*curr_speed > last_speed) {
		/* Ramp up slower for short spikes.
		 * This avoids fans ramping up
		 * when opening a browser. */
		if (*curr_speed > last_speed + STEPDOWN_MAX
		    && hot_secs <= SPIKE_MAX
		    && likely(temp < SPIKE_TEMP_MAX)) {
			*curr_speed = last_speed + STEPUP_SPIKE;
			hot = hot_secs + 1;
		}
	} else { /* *curr_speed < last_speed */
		/* Always ramp down slower. */
		*curr_speed = MAX(*curr_speed, last_speed - STEPDOWN_MAX);
	}
	DBG(fprintf(stderr, "%s:%d:%s: getting step: %d.\n", __FILE__, __LINE__, ASSERT_FUNC, *curr_speed));
	return hot;
}

#endif /* STEP_H */
