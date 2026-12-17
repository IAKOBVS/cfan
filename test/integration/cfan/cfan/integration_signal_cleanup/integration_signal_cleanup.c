static void
child_integration_signal_cleanup(void)
{
	fixture_reset();
	ensure_runtime();
	temptospeed = c_table_temptospeed_high;
	c_mode_setup();
	(void)find_curve();

	c_table_temps[0] = sysfs_like_path;
	wrap_access_fail_path = sysfs_like_path;
	wrap_glob_mode = 1;
	wrap_glob_result = sysfs_resolved_path;
	c_paths_sysfs_resolve();
	clear_wrappers();

	c_inits();
	c_sig_setup();
	raise(SIGINT);
	c_sig_handler(SIGINT);
	c_cleanup();
	c_mode_cleanup();
}

/* contract_integration_signal_cleanup */
static void
contract_integration_signal_cleanup(void)
{
	{
		int status = run_child(child_integration_signal_cleanup);
		EXPECT_EXIT(status, 0, "integration signal cleanup exits cleanly");
		char buf[16];
		for (unsigned int i = 0; i < LEN(c_fan_fds); ++i) {
			CHECK(read_file(fan_paths[i], buf, sizeof(buf)) == 3 && !strcmp(buf, "60\n"),
			      "integration restores default PWM");
			CHECK(read_file(fan_enable_paths[i], buf, sizeof(buf)) >= 1
			      && buf[0] == PWM_ENABLE_AUTO, "integration restores PWM_AUTO");
		}
		CHECK(access(CFAN_PATH "/" CFAN_FILE_LOCK, F_OK) == -1, "integration removes lock file");
		CHECK(access(CFAN_PATH "/" CFAN_FILE_CURVE, F_OK) == -1, "integration removes curve file");
	}
}
