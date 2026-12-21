static int init_sentinel_fd = -1;

static void
log_init_sentinels(void)
{
	if (init_sentinel_fd == -1)
		return;
	char out[64];
	unsigned int n = 0;
	for (unsigned int i = 0; i < LEN(c_temp_fds); ++i)
		out[n++] = c_temp_fds[i] == -1 ? '1' : '0';
	out[n++] = '|';
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i)
		out[n++] = c_fan_fds[i] == -1 ? '1' : '0';
	out[n++] = '\n';
	(void)!write(init_sentinel_fd, out, n);
	init_sentinel_fd = -1;
}

static void
child_init_permanent_fail(void)
{
	fixture_reset();
	for (unsigned int i = 0; i < LEN(c_temp_fds); ++i)
		c_temp_fds[i] = 1234;
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i)
		c_fan_fds[i] = 1234;
	wrap_open_fail_path = temp_paths[0];
	wrap_open_fail_left = -1;
	wrap_nanosleep_mode = 1;
	wrap_nanosleep_hook = log_init_sentinels;
	wrap_open_log_fd = child_log_fd;
	c_init();
}

static void
child_init_fan_fail(void)
{
	fixture_reset();
	wrap_open_fail_path = fan_paths[0];
	wrap_open_fail_left = -1;
	wrap_nanosleep_mode = 1;
	c_init();
}

static void
child_init_temp_fail_no_errno(void)
{
	fixture_reset();
	wrap_open_fail_path = temp_paths[0];
	wrap_open_fail_left = -1;
	wrap_open_errno = 0;
	wrap_nanosleep_mode = 1;
	c_init();
}

static void
child_init_fan_fail_no_errno(void)
{
	fixture_reset();
	wrap_open_fail_path = fan_paths[0];
	wrap_open_fail_left = -1;
	wrap_open_errno = 0;
	wrap_nanosleep_mode = 1;
	c_init();
}

static void
null_first_fan_on_open(const char *path)
{
	(void)path;
	c_table_fans[0] = NULL;
	wrap_open_hook = NULL;
}

static void
child_init_null_fan_entry(void)
{
	fixture_reset();
	wrap_open_hook = null_first_fan_on_open;
	wrap_nanosleep_mode = 1;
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
		int ps[2];
		if (pipe(p) == -1 || pipe(ps) == -1) { fail("pipe"); return; }
		child_log_fd = p[1];
		init_sentinel_fd = ps[1];
		int status = run_child(child_init_permanent_fail);
		child_log_fd = -1;
		init_sentinel_fd = -1;
		close(p[1]);
		close(ps[1]);
		char attempts[64] = "";
		ssize_t n = read(p[0], attempts, sizeof(attempts) - 1);
		close(p[0]);
		char sentinels[64] = "";
		ssize_t sn = read(ps[0], sentinels, sizeof(sentinels) - 1);
		close(ps[0]);
		clear_wrappers();
		EXPECT_ABORT(status, "exhausted temp open retries terminate");
		CHECK(n == 10, "ten temp open attempts before abort");
		CHECK(sn > 0, "sentinel state captured during retry");
		int all_sentinels = 1;
		for (ssize_t i = 0; i < sn; ++i)
			if (sentinels[i] == '0')
				all_sentinels = 0;
		CHECK(all_sentinels, "fd arrays fully sentinel-initialized before opens");
	}
	{
		EXPECT_ABORT(run_child(child_init_fan_fail), "fan open failure terminates");
		EXPECT_ABORT(run_child(child_init_temp_fail_no_errno),
		             "temp open failure without errno terminates");
		EXPECT_ABORT(run_child(child_init_fan_fail_no_errno),
		             "fan open failure without errno terminates");
	}
	{
		EXPECT_ABORT(run_child(child_init_null_fan_entry),
		             "null fan table entry terminates");
	}
}
