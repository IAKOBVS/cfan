static void
child_init_permanent_fail(void)
{
	fixture_reset();
	wrap_open_fail_path = temp_paths[0];
	wrap_open_fail_left = -1;
	wrap_nanosleep_mode = 1;
	wrap_open_log_fd = child_log_fd;
	c_init();
}

/* spec_c_init */
static void
contract_c_init(void)
{
	{
		fixture_reset();
		int p[2];
		if (pipe(p) == -1) { fail("pipe"); return; }
		wrap_open_fail_path = temp_paths[0];
		wrap_open_fail_left = 2;
		wrap_open_log_fd = p[1];
		wrap_nanosleep_mode = 1;
		c_init();
		close(p[1]);
		char attempts[32] = "";
		ssize_t n = read(p[0], attempts, sizeof(attempts) - 1);
		close(p[0]);
		clear_wrappers();
		CHECK(n == 3, "temp open retried exactly three times");
		for (unsigned int i = 0; i < LEN(c_temp_fds); ++i)
			CHECK(c_temp_fds[i] != -1, "temp fd opened after retries");
		for (unsigned int i = 0; i < LEN(c_fan_fds); ++i)
			CHECK(c_fan_fds[i] != -1, "fan fd opened by init");
		char buf[16];
		CHECK(read_file(fan_enable_paths[0], buf, sizeof(buf)) >= 1
		      && buf[0] == PWM_ENABLE_MANUAL, "init enables manual control");
	}
	{
		int p[2];
		if (pipe(p) == -1) { fail("pipe"); return; }
		child_log_fd = p[1];
		int status = run_child(child_init_permanent_fail);
		child_log_fd = -1;
		close(p[1]);
		char attempts[64] = "";
		ssize_t n = read(p[0], attempts, sizeof(attempts) - 1);
		close(p[0]);
		clear_wrappers();
		EXPECT_ABORT(status, "exhausted temp open retries terminate");
		CHECK(n == 10, "ten temp open attempts before abort");
	}
}
