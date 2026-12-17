/* contract_integration_sysfs_curve_pwm */
static void
contract_integration_sysfs_curve_pwm(void)
{
	{
		fixture_reset();
		ensure_runtime();
		write_file(CFAN_PATH "/" CFAN_FILE_CURVE, "high\n", 5);
		CHECK(find_curve() == c_table_temptospeed_high, "integration selects high curve");
		temptospeed = c_table_temptospeed_high;

		c_table_temps[0] = sysfs_like_path;
		wrap_access_fail_path = sysfs_like_path;
		wrap_glob_mode = 1;
		wrap_glob_result = sysfs_resolved_path;
		c_paths_sysfs_resolve();
		clear_wrappers();

		c_temp_fds[0] = open(sysfs_resolved_path, O_RDONLY);
		fake_nvml.temps[0] = 40;
		fake_nvml.temps[1] = 40;
		c_fans_enable();
		for (unsigned int i = 0; i < LEN(c_fan_fds); ++i)
			c_fan_fds[i] = open(fan_paths[i], O_WRONLY);
		wrap_nanosleep_mode = 2;
		c_mainloop();
		clear_wrappers();

		char buf[16];
		for (unsigned int i = 0; i < LEN(c_fan_fds); ++i) {
			CHECK(read_file(fan_paths[i], buf, sizeof(buf)) == 4 && !strcmp(buf, "255\n"),
			      "integration applies full high-curve PWM at 72C");
			CHECK(read_file(fan_enable_paths[i], buf, sizeof(buf)) >= 1
			      && buf[0] == PWM_ENABLE_MANUAL, "integration keeps manual fan control");
		}
	}
}
