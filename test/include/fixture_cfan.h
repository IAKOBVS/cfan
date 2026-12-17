#ifndef CFAN_TEST_FIXTURE_CFAN_H
#define CFAN_TEST_FIXTURE_CFAN_H 1

static void
fixture_reset_cfan(void)
{
	fixture_reset();
}

static TEST_UNUSED void
setup_cleanup_state(void)
{
	fixture_reset_cfan();
	ensure_runtime();
	for (unsigned int i = 0; i < LEN(c_fan_fds); ++i) {
		c_fan_fds[i] = open(fan_paths[i], O_WRONLY | O_TRUNC);
		write_file(fan_paths[i], "51\n", 3);
		write_file(fan_enable_paths[i], "1\n", 2);
	}
}

#endif /* CFAN_TEST_FIXTURE_CFAN_H */
