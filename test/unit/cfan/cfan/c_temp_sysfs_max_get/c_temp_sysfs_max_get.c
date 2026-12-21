static void
child_temp_sysfs_max_bad_fd(void)
{
	fixture_reset();
	c_temp_fds[0] = -2;
	(void)c_temp_sysfs_max_get();
}

/* spec_c_temp_sysfs_max_get */
static void
contract_c_temp_sysfs_max_get(void)
{
	{
		/* spec_c_temp_sysfs_max_get */
		fixture_reset();
		c_temp_fds[0] = open(temp_paths[0], O_RDONLY);
		if (LEN(c_temp_fds) > 1)
			c_temp_fds[1] = open(sysfs_resolved_path, O_RDONLY);
		CHECK(c_temp_sysfs_max_get() == (LEN(c_temp_fds) > 1 ? 72 : 55),
		      "sysfs max across available sensors");
	}
	{
		fixture_reset();
		CHECK(c_temp_sysfs_max_get() == (unsigned int)-1, "all sysfs sensors failed");
	}
	{
		fixture_reset();
		c_temp_fds[0] = open(temp_paths[0], O_RDONLY);
		if (LEN(c_temp_fds) > 1)
			c_temp_fds[1] = -1;
		CHECK(c_temp_sysfs_max_get() == 55, "one failed sysfs sensor is skipped");
	}
	{
		fixture_reset();
		write_file(temp_paths[0], "55\n", 3);
		c_temp_fds[0] = open(temp_paths[0], O_RDONLY);
		for (unsigned int i = 1; i < LEN(c_temp_fds); ++i)
			c_temp_fds[i] = -1;
		CHECK(c_temp_sysfs_max_get() == (unsigned int)-1, "malformed sensor data is skipped");
	}
	{
		fixture_reset();
		write_file(temp_paths[0], "100000\n", 7);
		c_temp_fds[0] = open(temp_paths[0], O_RDONLY);
		for (unsigned int i = 1; i < LEN(c_temp_fds); ++i)
			c_temp_fds[i] = -1;
		CHECK(c_temp_sysfs_max_get() == 100, "four-digit millidegree value is parsed");
	}
	{
		EXPECT_ABORT(run_child(child_temp_sysfs_max_bad_fd),
		             "fd below the sentinel terminates");
	}
}
