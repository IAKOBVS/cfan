static void
child_cfan_help(void)
{
	char *argv[] = {(char *)"cfan", (char *)"--help", NULL};
	(void)cfan_main(2, argv);
}

static void
child_cfan_invalid(void)
{
	char *argv[] = {(char *)"cfan", (char *)"--bogus", NULL};
	(void)cfan_main(2, argv);
}

static void
child_cfan_medium(void)
{
	fixture_reset();
	c_sig_caught = 1;
	char *argv[] = {(char *)"cfan", (char *)"--medium", NULL};
	(void)cfan_main(2, argv);
}

static void
child_cfan_high(void)
{
	fixture_reset();
	c_sig_caught = 1;
	char *argv[] = {(char *)"cfan", (char *)"--high", NULL};
	(void)cfan_main(2, argv);
}

static void
child_cfan_default(void)
{
	fixture_reset();
	c_sig_caught = 1;
	char *argv[] = {(char *)"cfan", NULL};
	(void)cfan_main(1, argv);
}

/* spec_main_cfan */
static void
contract_main(void)
{
	{
		char *out = NULL;
		size_t len = 0;
		int status = capture_child(child_cfan_help, STDOUT_FILENO, &out, &len);
		EXPECT_EXIT(status, 0, "cfan --help exits success");
		CHECK(out != NULL && strstr(out, "Usage: cfan") != NULL, "cfan --help prints usage");
		free(out);
	}
	{
		char *out = NULL;
		size_t len = 0;
		int status = capture_child(child_cfan_invalid, STDERR_FILENO, &out, &len);
		EXPECT_EXIT(status, EXIT_FAILURE, "invalid option exits failure");
		CHECK(out != NULL && strstr(out, "Usage: cfan") != NULL, "invalid option prints usage");
		free(out);
	}
	{
		char *out = NULL;
		size_t len = 0;
		int status = capture_child(child_cfan_medium, STDOUT_FILENO, &out, &len);
		EXPECT_EXIT(status, 0, "cfan --medium exits success");
		CHECK(out != NULL && strstr(out, "medium fan speed") != NULL, "medium option message");
		free(out);
		char buf[16];
		CHECK(read_file(fan_enable_paths[0], buf, sizeof(buf)) >= 1
		      && buf[0] == PWM_ENABLE_AUTO, "cfan main restores auto mode");
		CHECK(access(CFAN_PATH "/" CFAN_FILE_LOCK, F_OK) == -1, "cfan main removes lock");
	}
	{
		char *out = NULL;
		size_t len = 0;
		int status = capture_child(child_cfan_high, STDOUT_FILENO, &out, &len);
		EXPECT_EXIT(status, 0, "cfan --high exits success");
		CHECK(out != NULL && strstr(out, "high fan speed") != NULL, "high option message");
		free(out);
	}
	if (FAN_CURVE_DEFAULT == c_table_temptospeed_med
	    || FAN_CURVE_DEFAULT == c_table_temptospeed_high) {
		char *out = NULL;
		size_t len = 0;
		int status = capture_child(child_cfan_default, STDOUT_FILENO, &out, &len);
		EXPECT_EXIT(status, 0, "cfan with no options exits success");
		CHECK(out != NULL && len == 0, "cfan default prints nothing");
		free(out);
		CHECK(access(CFAN_PATH "/" CFAN_FILE_LOCK, F_OK) == -1, "cfan default removes lock");
		CHECK(access(CFAN_PATH "/" CFAN_FILE_CURVE, F_OK) == -1, "cfan default removes curve");
	}
}
