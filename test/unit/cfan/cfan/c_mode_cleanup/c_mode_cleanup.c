/* spec_c_mode_cleanup */
static void
contract_c_mode_cleanup(void)
{
	{
		fixture_reset();
		ensure_runtime();
		write_file(CFAN_PATH "/" CFAN_FILE_CURVE, "high\n", 5);
		write_file(CFAN_PATH "/" CFAN_FILE_LOCK, "", 0);
		c_mode_cleanup();
		CHECK(access(CFAN_PATH "/" CFAN_FILE_CURVE, F_OK) == -1, "curve file removed");
		CHECK(access(CFAN_PATH "/" CFAN_FILE_LOCK, F_OK) == -1, "lock file removed");
		CHECK(access(CFAN_PATH, F_OK) == -1, "runtime dir removed");
		c_mode_cleanup();
	}
}
