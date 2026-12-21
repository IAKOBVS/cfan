static unsigned int
temp_fail_source(void)
{
	return (unsigned int)-1;
}

static unsigned int
temp_fixed_source(void)
{
	return 77;
}

static unsigned int
temp_zero_source(void)
{
	return 0;
}

/* Override every source after the sysfs one, whatever the table length. */
static void
set_extra_sources(unsigned int (*fn)(void))
{
	for (unsigned int i = 1; i < LEN(c_table_fn_temps); ++i)
		c_table_fn_temps[i] = fn;
}

static void
child_temp_max_null_source(void)
{
	fixture_reset();
	c_table_fn_temps[0] = NULL;
	(void)c_temp_max_get();
}

/* spec_c_temp_max_get */
static void
contract_c_temp_max_get(void)
{
	{
		/* spec_c_temp_max_get */
		fixture_reset();
		c_temp_fds[0] = open(temp_paths[0], O_RDONLY);
		CHECK(c_temp_max_get() == 72, "max across sysfs and NVML sources");
	}
	{
		fixture_reset();
		c_table_fn_temps[0] = temp_fail_source;
		set_extra_sources(temp_fail_source);
		CHECK(c_temp_max_get() == (unsigned int)-1, "all temperature sources failed");
	}
	{
		fixture_reset();
		c_table_fn_temps[0] = temp_fail_source;
		set_extra_sources(temp_fixed_source);
		CHECK(c_temp_max_get() == 77, "one temperature source failed");
	}
	{
		fixture_reset();
		c_table_fn_temps[0] = temp_zero_source;
		set_extra_sources(temp_fail_source);
		CHECK(c_temp_max_get() == 0, "zero temperature is valid, not a failure");
	}
	{
		/* The binaryfs GPU source (90) beats the NVML fixture (72). */
		fixture_reset();
		c_temp_fds[0] = open(temp_paths[0], O_RDONLY);
		c_table_fn_temps[1] = c_temp_gpu_bfs_get;
		if (LEN(c_table_fn_temps) > 2)
			c_table_fn_temps[2] = nv_temp_gpu_get_max;
		bfs_counter_set(CFAN_GPU_BFS_PATH, 90);
		CHECK(c_temp_max_get() == 90, "binaryfs GPU source participates in the max");
	}
	{
		fixture_reset();
		c_temp_fds[0] = open(temp_paths[0], O_RDONLY);
		c_table_fn_temps[1] = c_temp_gpu_bfs_get;
		if (LEN(c_table_fn_temps) > 2)
			c_table_fn_temps[2] = nv_temp_gpu_get_max;
		CHECK(c_temp_max_get() == 72, "missing binaryfs counter falls back to other sources");
	}
	{
		EXPECT_ABORT(run_child(child_temp_max_null_source),
		             "null temperature source terminates");
	}
}
