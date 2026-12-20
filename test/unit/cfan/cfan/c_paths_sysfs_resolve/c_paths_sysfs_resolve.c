static void
child_paths_sysfs_resolve_fail(void)
{
	fixture_reset();
	c_table_temps[0] = sysfs_like_path;
	wrap_access_fail_path = sysfs_like_path;
	wrap_glob_mode = 3;
	c_paths_sysfs_resolve();
}

static void
child_paths_sysfs_resolve_fail_no_errno(void)
{
	fixture_reset();
	c_table_temps[0] = sysfs_like_path;
	wrap_access_fail_path = sysfs_like_path;
	wrap_access_errno = 0;
	wrap_regcomp_fail = 1;
	errno = 0;
	c_paths_sysfs_resolve();
}

/* spec_c_paths_sysfs_resolve */
static void
contract_c_paths_sysfs_resolve(void)
{
	{
		fixture_reset();
		c_table_fans[0] = sysfs_like_path;
		c_table_fans_enable[0] = sysfs_like_path;
		c_table_temps[0] = sysfs_like_path;
		c_paths_sysfs_resolve();
		CHECK(c_table_fans[0] == sysfs_like_path, "fan path unchanged");
		CHECK(c_table_fans_enable[0] == sysfs_like_path, "enable path unchanged");
		CHECK(c_table_temps[0] == sysfs_like_path, "temp path unchanged");
	}
	{
		fixture_reset();
		c_table_temps[0] = sysfs_like_path;
		wrap_access_fail_path = sysfs_like_path;
		wrap_glob_mode = 1;
		wrap_glob_result = sysfs_resolved_path;
		c_paths_sysfs_resolve();
		clear_wrappers();
		CHECK(c_table_temps[0] != sysfs_like_path, "resolved path replaced in table");
		CHECK(!strcmp(c_table_temps[0], sysfs_resolved_path), "resolved path contents");
	}
	{
		EXPECT_ABORT(run_child(child_paths_sysfs_resolve_fail), "path resolution failure terminates");
		EXPECT_ABORT(run_child(child_paths_sysfs_resolve_fail_no_errno),
		             "path resolution failure without errno terminates");
	}
}
