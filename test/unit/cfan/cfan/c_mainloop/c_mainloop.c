static unsigned char bad_curve[1] = {0};

static void
child_mainloop_bad_ramp(void)
{
	fixture_reset();
	temptospeed = bad_curve;
	c_mainloop();
}

static void
child_mainloop_temp_fail(void)
{
	fixture_reset();
	c_table_fn_temps[0] = c_temp_sysfs_max_get;
	if (LEN(c_table_fn_temps) > 1)
		c_table_fn_temps[1] = c_temp_sysfs_max_get;
	wrap_nanosleep_mode = 2;
	c_mainloop();
}

/* spec_c_mainloop */
static void
contract_c_mainloop(void)
{
	{
		fixture_reset();
		ensure_runtime();
		fake_nvml.temps[0] = 40;
		fake_nvml.temps[1] = 40;
		c_temp_fds[0] = open(temp_paths[0], O_RDONLY);
		for (unsigned int i = 0; i < LEN(c_fan_fds); ++i)
			c_fan_fds[i] = open(fan_paths[i], O_WRONLY);
		wrap_nanosleep_mode = 2;
		c_mainloop();
		clear_wrappers();
		char buf[16];
		CHECK(read_file(fan_paths[0], buf, sizeof(buf)) == 3 && !strcmp(buf, "55\n"),
		      "mainloop applies curve speed through ramp");
	}
	{
		fixture_reset();
		ensure_runtime();
		fake_nvml.temps[0] = 40;
		fake_nvml.temps[1] = 40;
		c_temp_fds[0] = open(temp_paths[0], O_RDONLY);
		for (unsigned int i = 0; i < LEN(c_fan_fds); ++i) {
			write_file(fan_paths[i], "106\n", 4);
			c_fan_fds[i] = open(fan_paths[i], O_WRONLY);
		}
		wrap_nanosleep_mode = 2;
		c_mainloop();
		clear_wrappers();
		char buf[16];
		CHECK(read_file(fan_paths[0], buf, sizeof(buf)) == 4 && !strcmp(buf, "106\n"),
		      "equal speed skips redundant PWM write");
	}
	{
		EXPECT_ABORT(run_child(child_mainloop_bad_ramp), "invalid ramp config terminates");
	}
	{
		EXPECT_ABORT(run_child(child_mainloop_temp_fail), "all temperature failure terminates");
	}
}
