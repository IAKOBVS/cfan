static void
child_speeds_set_fail(void)
{
	fixture_reset();
	c_fan_fds[0] = -1;
	(void)c_speeds_set(10);
}

static void
child_speeds_set_pwrite_fail(void)
{
	fixture_reset();
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i)
		c_fan_fds[i] = open(fan_paths[i], O_WRONLY | O_TRUNC);
	inject_pwrite_mode = 4;
	(void)c_speeds_set(10);
}

static void
child_speeds_set_pwrite_zero(void)
{
	fixture_reset();
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i)
		c_fan_fds[i] = open(fan_paths[i], O_WRONLY | O_TRUNC);
	errno = 0;
	inject_pwrite_mode = 2;
	(void)c_speeds_set(10);
}

static void
child_speeds_write_bad_speed(void)
{
	(void)c_speeds_write(256);
}

static void
child_speeds_write_bad_fd(void)
{
	fixture_reset();
	c_fan_fds[0] = -2;
	(void)c_speeds_write(10);
}

static void
child_speeds_set_bad_speed(void)
{
	(void)c_speeds_set(256);
}

/* spec_c_speeds_set */
static void
contract_c_speeds_set(void)
{
	{
		fixture_reset();
		for (unsigned int i = 0; i < LEN(c_fan_fds); ++i)
			c_fan_fds[i] = open(fan_paths[i], O_WRONLY | O_TRUNC);
		CHECK(c_speeds_set(123) == 0, "speeds set return");
		char buf[16];
		for (unsigned int i = 0; i < LEN(c_fan_fds); ++i) {
			CHECK(read_file(fan_paths[i], buf, sizeof(buf)) == 4 && !strcmp(buf, "123\n"),
			      "speeds set writes all fans");
			CHECK(lseek(c_fan_fds[i], 0, SEEK_CUR) == 0, "speeds set keeps offset at zero");
		}
	}
	{
		fixture_reset();
		for (unsigned int i = 0; i < LEN(c_fan_fds); ++i)
			c_fan_fds[i] = open(fan_paths[i], O_WRONLY | O_TRUNC);
		CHECK(c_speeds_set(0) == 0, "speed zero");
		char buf[16];
		CHECK(read_file(fan_paths[0], buf, sizeof(buf)) == 2 && !strcmp(buf, "0\n"), "speed zero text");
		CHECK(c_speeds_set(255) == 0, "speed 255");
		CHECK(read_file(fan_paths[0], buf, sizeof(buf)) == 4 && !strcmp(buf, "255\n"), "speed 255 text");
	}
	{
		fixture_reset();
		for (unsigned int i = 0; i < LEN(c_fan_fds); ++i)
			c_fan_fds[i] = open(fan_paths[i], O_RDWR | O_TRUNC);
		CHECK(lseek(c_fan_fds[0], 5, SEEK_SET) == 5, "offset setup");
		CHECK(c_speeds_set(66) == 0, "speeds set with moved offset");
		CHECK(lseek(c_fan_fds[0], 0, SEEK_CUR) == 5, "pwrite leaves fd offset unchanged");
	}
	{
		EXPECT_ABORT(run_child(child_speeds_set_fail), "bad fan fd terminates");
	}
	{
		EXPECT_ABORT(run_child(child_speeds_set_pwrite_fail),
		             "pwrite error terminates");
		EXPECT_ABORT(run_child(child_speeds_set_pwrite_zero),
		             "pwrite returning zero without errno terminates");
	}
	{
		EXPECT_ABORT(run_child(child_speeds_write_bad_speed),
		             "speeds write above 255 terminates");
		EXPECT_ABORT(run_child(child_speeds_write_bad_fd),
		             "speeds write with fd below the sentinel terminates");
		EXPECT_ABORT(run_child(child_speeds_set_bad_speed),
		             "speeds set above 255 terminates");
	}
}
