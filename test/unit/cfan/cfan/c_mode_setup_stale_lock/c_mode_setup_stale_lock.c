static void
child_mode_setup_stale_lock(void)
{
	fixture_reset();
	temptospeed = c_table_temptospeed_med;
	ensure_runtime();
	/* A SIGKILLed instance leaves the lock file behind with no owner. */
	write_file(CFAN_PATH "/" CFAN_FILE_LOCK, "", 0);
	c_mode_setup();
}

/* spec_c_mode_setup */
static void
contract_c_mode_setup_stale_lock(void)
{
	fixture_reset();
	char *out = NULL;
	size_t len = 0;
	int status = capture_child(child_mode_setup_stale_lock, STDERR_FILENO, &out, &len);
	EXPECT_EXIT(status, EXIT_SUCCESS, "stale lock is taken over");
	CHECK(out != NULL && strstr(out, "another instance") == NULL,
	      "stale lock is not reported as a running instance");
	free(out);
	remove_runtime();
}
