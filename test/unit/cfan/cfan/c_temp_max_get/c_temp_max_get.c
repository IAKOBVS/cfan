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
		c_table_fn_temps[1] = temp_fail_source;
		CHECK(c_temp_max_get() == (unsigned int)-1, "all temperature sources failed");
	}
	{
		fixture_reset();
		c_table_fn_temps[0] = temp_fail_source;
		c_table_fn_temps[1] = temp_fixed_source;
		CHECK(c_table_fn_temps[1]() == 77, "fixed temperature source");
		CHECK(c_temp_max_get() == 77, "one temperature source failed");
	}
}
