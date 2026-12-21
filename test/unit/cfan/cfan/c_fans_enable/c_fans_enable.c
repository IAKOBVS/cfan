static void
child_fans_enable_fail(void)
{
	fixture_reset();
	c_table_fans_enable[LEN(c_table_fans_enable) - 1] = "/tmp/opencode/no-such-dir/pwm_enable";
	c_fans_enable();
}

static void
child_fans_enable_fail_no_errno(void)
{
	fixture_reset();
	errno = 0;
	inject_write_mode = 2;
	c_fans_enable();
}

static void
child_fans_enable_null(void)
{
	fixture_reset();
	c_table_fans_enable[0] = NULL;
	c_fans_enable();
}

/* spec_c_fans_enable */
static void
contract_c_fans_enable(void)
{
	{
		fixture_reset();
		c_fans_enable();
		char buf[16];
		for (unsigned int i = 0; i < LEN(c_table_fans_enable); ++i) {
			CHECK(read_file(fan_enable_paths[i], buf, sizeof(buf)) >= 1
			      && buf[0] == PWM_ENABLE_MANUAL, "fans enabled manually");
		}
	}
	{
		int status = run_child(child_fans_enable_fail);
		CHECK(WIFSIGNALED(status), "fan enable failure terminates process");
	}
	{
		int status = run_child(child_fans_enable_fail_no_errno);
		CHECK(WIFSIGNALED(status), "fan enable failure without errno terminates process");
	}
	{
		EXPECT_ABORT(run_child(child_fans_enable_null), "null enable path terminates");
	}
}
