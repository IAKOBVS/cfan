#define CFAN_ATTACKER_DIR "/tmp/opencode/cfan-attacker"

static void
child_mode_setup_symlink(void)
{
	fixture_reset();
	temptospeed = c_table_temptospeed_med;
	/* Plant a symlink where the runtime directory is expected. */
	(void)unlink(CFAN_PATH);
	(void)mkdir(CFAN_ATTACKER_DIR, 0777);
	(void)unlink(CFAN_ATTACKER_DIR "/" CFAN_FILE_LOCK);
	(void)unlink(CFAN_ATTACKER_DIR "/" CFAN_FILE_CURVE);
	if (symlink(CFAN_ATTACKER_DIR, CFAN_PATH) != 0)
		_exit(2);
	c_mode_setup();
}

/* spec_c_mode_setup */
static void
contract_c_mode_setup_symlink(void)
{
	fixture_reset();
	char *out = NULL;
	size_t len = 0;
	int status = capture_child(child_mode_setup_symlink, STDERR_FILENO, &out, &len);
	EXPECT_EXIT(status, EXIT_FAILURE, "symlinked runtime dir is refused");
	CHECK(access(CFAN_ATTACKER_DIR "/" CFAN_FILE_LOCK, F_OK) == -1,
	      "no lock file created through the symlink");
	CHECK(access(CFAN_ATTACKER_DIR "/" CFAN_FILE_CURVE, F_OK) == -1,
	      "no curve file created through the symlink");
	free(out);
	(void)unlink(CFAN_PATH);
	remove_runtime();
}
