/* spec_c_cleanup */
static void
contract_c_cleanup(void)
{
	{
		setup_cleanup_state();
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
		c_fan_fds[2] = -1;
		c_cleanup();
		char buf[16];
		CHECK(read_file(fan_paths[0], buf, sizeof(buf)) == 3 && !strcmp(buf, "51\n"),
		      "mixed fds skip all speed writes");
		CHECK(read_file(fan_paths[3], buf, sizeof(buf)) == 3 && !strcmp(buf, "51\n"),
		      "mixed fds skip later speed writes");
		CHECK(read_file(fan_enable_paths[2], buf, sizeof(buf)) >= 1
		      && buf[0] == PWM_ENABLE_AUTO, "mixed fds restore auto mode");
	}
}
