static void
child_step_null_curr(void)
{
	(void)c_step_get(NULL, 50, 60, 0);
}

static void
child_step_curr_over(void)
{
	unsigned int curr = 256;
	(void)c_step_get(&curr, 50, 60, 0);
}

static void
child_step_last_over(void)
{
	unsigned int curr = 100;
	(void)c_step_get(&curr, 256, 60, 0);
}

static void
child_step_temp_sentinel(void)
{
	unsigned int curr = 100;
	(void)c_step_get(&curr, 50, (unsigned int)-1, 0);
}

/* spec_c_step_get */
static void
contract_c_step_get(void)
{
	{
		unsigned int curr = 100, last = 50;
		unsigned int hot = c_step_get(&curr, last, 60, 0);
		if (curr != 54 || hot != 1) fail("spike");
	}
	{
		unsigned int curr = 100, last = 50;
		unsigned int hot = c_step_get(&curr, last, 60, SPIKE_MAX + 1);
		if (curr != 100 || hot != 0) fail("hot exceeded");
	}
	{
		unsigned int curr = 100, last = 50;
		unsigned int hot = c_step_get(&curr, last, SPIKE_TEMP_MAX, 0);
		if (curr != 100 || hot != 0) fail("hightemp");
	}
	{
		unsigned int curr = 55, last = 50;
		unsigned int hot = c_step_get(&curr, last, 60, 0);
		if (curr != 55 || hot != 0) fail("small rise");
	}
	{
		unsigned int curr = 30, last = 50;
		unsigned int hot = c_step_get(&curr, last, 60, 0);
		if (curr != 42 || hot != 0) fail("sharp down");
	}
	{
		unsigned int curr = 44, last = 50;
		unsigned int hot = c_step_get(&curr, last, 60, 0);
		if (curr != 44 || hot != 0) fail("gentle down");
	}
	{
		unsigned int curr = 42, last = 50;
		unsigned int hot = c_step_get(&curr, last, 60, 0);
		if (curr != 42 || hot != 0) fail("down boundary");
	}
	{
		unsigned int curr = 50, last = 50;
		unsigned int hot = c_step_get(&curr, last, 60, 0);
		if (curr != 50 || hot != 0) fail("equal");
	}
	{
		unsigned int curr = 50;
		unsigned int hot = c_step_get(&curr, 50, 60, 5);
		CHECK(curr == 50 && hot == 0, "equal speed with nonzero hot_secs");
	}
	{
		EXPECT_ABORT(run_child(child_step_null_curr), "null speed pointer terminates");
		EXPECT_ABORT(run_child(child_step_curr_over), "curr speed above 255 terminates");
		EXPECT_ABORT(run_child(child_step_last_over), "last speed above 255 terminates");
		EXPECT_ABORT(run_child(child_step_temp_sentinel), "failed-sensor sentinel temp terminates");
	}
}
