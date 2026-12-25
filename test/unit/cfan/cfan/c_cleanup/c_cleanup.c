static void
cleanup_seed_runtime_files(void)
{
	ensure_runtime();
	write_file(CFAN_PATH "/" CFAN_FILE_LOCK, "", 0);
	write_file(CFAN_PATH "/" CFAN_FILE_CURVE, "medium\n", 7);
}

static void
child_cleanup_speed_fail(void)
{
	setup_cleanup_state();
	cleanup_seed_runtime_files();
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i) {
		close(c_fan_fds[i]);
		c_fan_fds[i] = open(fan_paths[i], O_RDONLY);
	}
	c_cleanup();
}

static void
child_cleanup_enable_fail(void)
{
	setup_cleanup_state();
	cleanup_seed_runtime_files();
	for (unsigned int i = 0; i < LEN(c_table_fans_enable); ++i)
		c_table_fans_enable[i] = "/tmp/opencode/cfan-fixture";
	c_cleanup();
}

static void
child_cleanup_bad_fan_fd(void)
{
	setup_cleanup_state();
	c_fan_fds[0] = -2;
	c_cleanup();
}

static void
child_cleanup_late_bad_fan_fd(void)
{
	setup_cleanup_state();
	c_fan_fds[0] = -1;
	c_fan_fds[1] = -2;
	c_cleanup();
}

static void
child_cleanup_bad_temp_fd(void)
{
	setup_cleanup_state();
	c_temp_fds[0] = -2;
	c_cleanup();
}

/* spec_c_cleanup */
static void
contract_c_cleanup(void)
{
	{
		setup_cleanup_state();
#if CFAN_TEMP_CPU_BFS
		write_file(temp_paths[0], "58000\n", 6);
		c_temp_fds[0] = open(temp_paths[0], O_RDONLY);
		CHECK(c_temp_sysfs_max_get() == 58, "cleanup fixture publishes CPU temp");
		CHECK(access(CFAN_CPU_BFS_PATH, F_OK) == 0, "cleanup fixture CPU counter exists");
#endif
		c_cleanup();
		char buf[16];
		for (unsigned int i = 0; i < LEN(c_fan_fds); ++i) {
			CHECK(read_file(fan_paths[i], buf, sizeof(buf)) == 3 && !strcmp(buf, "60\n"),
			      "cleanup writes default speed");
			CHECK(read_file(fan_enable_paths[i], buf, sizeof(buf)) >= 1
			      && buf[0] == PWM_ENABLE_AUTO, "cleanup restores auto mode");
			CHECK(fcntl(c_fan_fds[i], F_GETFD) == -1, "cleanup closes fan fds");
		}
		CHECK(access(CFAN_PATH "/" CFAN_FILE_LOCK, F_OK) == -1, "cleanup removes lock");
#if CFAN_TEMP_CPU_BFS
		CHECK(access(CFAN_CPU_BFS_PATH, F_OK) == -1, "cleanup removes CPU counter");
#endif
	}
	{
		setup_cleanup_state();
		for (unsigned int i = 0; i < LEN(c_fan_fds); ++i)
			c_fan_fds[i] = -1;
		c_cleanup();
		char buf[16];
		for (unsigned int i = 0; i < LEN(c_fan_fds); ++i) {
			CHECK(read_file(fan_paths[i], buf, sizeof(buf)) == 3 && !strcmp(buf, "51\n"),
			      "invalid fds skip default speed write");
			CHECK(read_file(fan_enable_paths[i], buf, sizeof(buf)) >= 1
			      && buf[0] == PWM_ENABLE_AUTO, "auto mode still restored");
		}
	}
	{
		setup_cleanup_state();
		c_fan_fds[LEN(c_fan_fds) - 1] = -1;
		c_cleanup();
		char buf[16];
		CHECK(read_file(fan_paths[0], buf, sizeof(buf)) == 3 && !strcmp(buf, "51\n"),
		      "mixed fds skip all speed writes");
		CHECK(read_file(fan_paths[LEN(fan_paths) - 1], buf, sizeof(buf)) == 3
		      && !strcmp(buf, "51\n"), "mixed fds skip later speed writes");
		CHECK(read_file(fan_enable_paths[LEN(fan_enable_paths) - 1], buf, sizeof(buf)) >= 1
		      && buf[0] == PWM_ENABLE_AUTO, "mixed fds restore auto mode");
	}
	{
		setup_cleanup_state();
		for (unsigned int i = 0; i < LEN(c_temp_fds); ++i)
			c_temp_fds[i] = open(temp_paths[i], O_RDONLY);
		c_cleanup();
		for (unsigned int i = 0; i < LEN(c_temp_fds); ++i)
			CHECK(fcntl(c_temp_fds[i], F_GETFD) == -1, "cleanup closes temp fds");
	}
	{
		int status = run_child(child_cleanup_speed_fail);
		EXPECT_EXIT(status, 0, "persistent speed write failure does not recurse");
		CHECK(access(CFAN_PATH "/" CFAN_FILE_LOCK, F_OK) == -1, "lock removed after speed failure");
		CHECK(access(CFAN_PATH "/" CFAN_FILE_CURVE, F_OK) == -1, "curve removed after speed failure");
		char buf[16];
		for (unsigned int i = 0; i < LEN(fan_enable_paths); ++i)
			CHECK(read_file(fan_enable_paths[i], buf, sizeof(buf)) >= 1
			      && buf[0] == PWM_ENABLE_AUTO, "auto restored despite speed failure");
	}
	{
		int status = run_child(child_cleanup_enable_fail);
		EXPECT_EXIT(status, 0, "persistent enable write failure does not recurse");
		CHECK(access(CFAN_PATH "/" CFAN_FILE_LOCK, F_OK) == -1, "lock removed after enable failure");
		CHECK(access(CFAN_PATH "/" CFAN_FILE_CURVE, F_OK) == -1, "curve removed after enable failure");
		char buf[16];
		for (unsigned int i = 0; i < LEN(fan_paths); ++i)
			CHECK(read_file(fan_paths[i], buf, sizeof(buf)) == 3 && !strcmp(buf, "60\n"),
			      "default speed still written despite enable failure");
	}
	{
		EXPECT_ABORT(run_child(child_cleanup_bad_fan_fd),
		             "fan fd below the sentinel terminates");
		EXPECT_ABORT(run_child(child_cleanup_late_bad_fan_fd),
		             "fan fd below the sentinel after an early break terminates");
		EXPECT_ABORT(run_child(child_cleanup_bad_temp_fd),
		             "temp fd below the sentinel terminates");
	}
}
