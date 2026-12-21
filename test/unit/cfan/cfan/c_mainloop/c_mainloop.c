static unsigned char bad_curve[1] = {0};

static void
child_mainloop_bad_ramp(void)
{
	fixture_reset();
	errno = EINVAL;
	temptospeed = bad_curve;
	c_mainloop();
}

static void
child_mainloop_bad_ramp_no_errno(void)
{
	fixture_reset();
	errno = 0;
	temptospeed = bad_curve;
	c_mainloop();
}

static unsigned int
mainloop_fail_source(void)
{
	errno = 0;
	return (unsigned int)-1;
}

static unsigned int
mainloop_fail_source_errno(void)
{
	errno = EIO;
	return (unsigned int)-1;
}

static void
child_mainloop_temp_fail(void)
{
	fixture_reset();
	for (unsigned int i = 0; i < LEN(c_table_fn_temps); ++i)
		c_table_fn_temps[i] = mainloop_fail_source;
	wrap_nanosleep_mode = 2;
	c_mainloop();
}

static void
child_mainloop_temp_fail_errno(void)
{
	fixture_reset();
	for (unsigned int i = 0; i < LEN(c_table_fn_temps); ++i)
		c_table_fn_temps[i] = mainloop_fail_source_errno;
	wrap_nanosleep_mode = 2;
	c_mainloop();
}

static void
child_mainloop_speed_write_fail(void)
{
	fixture_reset();
	c_temp_fds[0] = open(temp_paths[0], O_RDONLY);
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i) {
		write_file(fan_paths[i], "0\n", 2);
		c_fan_fds[i] = open(fan_paths[i], O_WRONLY);
	}
	wrap_nanosleep_mode = 2;
	inject_pwrite_mode = 4;
	c_mainloop();
}

static void
child_mainloop_speed_write_fail_no_errno(void)
{
	fixture_reset();
	c_temp_fds[0] = open(temp_paths[0], O_RDONLY);
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i) {
		write_file(fan_paths[i], "0\n", 2);
		c_fan_fds[i] = open(fan_paths[i], O_WRONLY);
	}
	wrap_nanosleep_mode = 2;
	errno = 0;
	inject_pwrite_mode = 2;
	c_mainloop();
}

static void
child_mainloop_null_curve(void)
{
	fixture_reset();
	temptospeed = NULL;
	c_mainloop();
}

static void
child_mainloop_overspeed(void)
{
	fixture_reset();
	for (unsigned int i = 0; i < LEN(c_table_fans); ++i)
		write_file(fan_paths[i], "999\n", 4);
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
		EXPECT_ABORT(run_child(child_mainloop_bad_ramp_no_errno),
		             "invalid ramp config without errno terminates");
	}
	{
		EXPECT_ABORT(run_child(child_mainloop_temp_fail), "all temperature failure terminates");
		EXPECT_ABORT(run_child(child_mainloop_temp_fail_errno),
		             "temperature failure with errno terminates");
	}
	{
		EXPECT_ABORT(run_child(child_mainloop_speed_write_fail),
		             "speed write failure terminates");
		EXPECT_ABORT(run_child(child_mainloop_speed_write_fail_no_errno),
		             "speed write failure without errno terminates");
	}
	{
		EXPECT_ABORT(run_child(child_mainloop_null_curve), "null curve terminates");
		EXPECT_ABORT(run_child(child_mainloop_overspeed),
		             "fan speed above 255 terminates");
	}
}
