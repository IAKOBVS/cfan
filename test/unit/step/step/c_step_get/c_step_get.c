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
}
