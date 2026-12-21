static void
child_inits_null_callback(void)
{
	fixture_reset();
	c_table_fn_init[0] = NULL;
	c_inits();
}

/* spec_c_inits */
static void
contract_c_inits(void)
{
	{
		fixture_reset();
		const int init_calls = fake_nvml.init_calls;
		c_inits();
		for (unsigned int i = 0; i < LEN(c_temp_fds); ++i)
			CHECK(c_temp_fds[i] != -1, "c_inits opens temp sensors");
		for (unsigned int i = 0; i < LEN(c_fan_fds); ++i)
			CHECK(c_fan_fds[i] != -1, "c_inits opens fan outputs");
		char buf[16];
		CHECK(read_file(fan_enable_paths[0], buf, sizeof(buf)) >= 1
		      && buf[0] == PWM_ENABLE_MANUAL, "c_inits enables manual control");
		CHECK(fake_nvml.init_calls == init_calls + 1,
		      "c_inits invokes each configured init callback once");
	}
	{
		EXPECT_ABORT(run_child(child_inits_null_callback), "null init callback terminates");
	}
}
