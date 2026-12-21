static void
child_integration_init_fan_fail(void)
{
	fixture_reset();
	ensure_runtime();
	temptospeed = c_table_temptospeed_high;
	c_mode_setup();
	wrap_open_fail_path = fan_paths[0];
	wrap_open_fail_left = -1;
	wrap_nanosleep_mode = 1;
	c_init();
}

/* contract_integration_init_cleanup */
static void
contract_integration_init_cleanup(void)
{
	{
		fixture_reset();
		ensure_runtime();
		temptospeed = c_table_temptospeed_high;
		c_mode_setup();
		c_init();
		for (unsigned int i = 0; i < LEN(c_temp_fds); ++i)
			CHECK(c_temp_fds[i] != -1, "integration init opens temperature fds");
		for (unsigned int i = 0; i < LEN(c_fan_fds); ++i)
			CHECK(c_fan_fds[i] != -1, "integration init opens fan fds");
		char buf[16];
		for (unsigned int i = 0; i < LEN(c_table_fans_enable); ++i)
			CHECK(read_file(fan_enable_paths[i], buf, sizeof(buf)) >= 1
			      && buf[0] == PWM_ENABLE_MANUAL,
			      "integration init enables manual control");
		c_cleanup();
		for (unsigned int i = 0; i < LEN(c_fan_fds); ++i) {
			CHECK(read_file(fan_paths[i], buf, sizeof(buf)) == 3
			      && !strcmp(buf, "60\n"),
			      "integration cleanup restores default speed");
			CHECK(read_file(fan_enable_paths[i], buf, sizeof(buf)) >= 1
			      && buf[0] == PWM_ENABLE_AUTO,
			      "integration cleanup restores auto mode");
		}
		CHECK(access(CFAN_PATH "/" CFAN_FILE_LOCK, F_OK) == -1,
		      "integration cleanup removes lock file");
		CHECK(access(CFAN_PATH "/" CFAN_FILE_CURVE, F_OK) == -1,
		      "integration cleanup removes curve file");
	}
	{
		fixture_reset();
		ensure_runtime();
		temptospeed = c_table_temptospeed_high;
		c_mode_setup();
		wrap_open_fail_path = temp_paths[0];
		wrap_open_fail_left = 2;
		wrap_nanosleep_mode = 1;
		c_init();
		clear_wrappers();
		for (unsigned int i = 0; i < LEN(c_temp_fds); ++i)
			CHECK(c_temp_fds[i] != -1, "integration init retries temp open");
		c_cleanup();
	}
	{
		EXPECT_ABORT(run_child(child_integration_init_fan_fail),
		             "integration fan open failure terminates");
	}
}
