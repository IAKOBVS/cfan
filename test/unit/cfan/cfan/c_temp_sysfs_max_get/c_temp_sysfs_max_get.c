/* spec_c_temp_sysfs_max_get */
static void
contract_c_temp_sysfs_max_get(void)
{
	{
		/* spec_c_temp_sysfs_max_get */
		fixture_reset();
		c_temp_fds[0] = open(temp_paths[0], O_RDONLY);
		c_temp_fds[1] = open(sysfs_resolved_path, O_RDONLY);
		CHECK(c_temp_sysfs_max_get() == 72, "sysfs max of two sensors");
	}
	{
		fixture_reset();
		CHECK(c_temp_sysfs_max_get() == (unsigned int)-1, "all sysfs sensors failed");
	}
	{
		fixture_reset();
		c_temp_fds[1] = open(sysfs_resolved_path, O_RDONLY);
		CHECK(c_temp_sysfs_max_get() == 72, "one failed sysfs sensor is skipped");
	}
}
