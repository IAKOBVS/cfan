/* spec_c_mode_cleanup */
static void
contract_c_mode_cleanup(void)
{
	{
		fixture_reset();
		ensure_runtime();
		write_file(CFAN_PATH "/" CFAN_FILE_CURVE, "high\n", 5);
		write_file(CFAN_PATH "/" CFAN_FILE_LOCK, "", 0);
#if CFAN_TEMP_CPU_BFS
		write_file(CFAN_CPU_BFS_PATH, "cpu", 3);
#endif
		c_mode_cleanup();
		CHECK(access(CFAN_PATH "/" CFAN_FILE_CURVE, F_OK) == -1, "curve file removed");
		CHECK(access(CFAN_PATH "/" CFAN_FILE_LOCK, F_OK) == -1, "lock file removed");
#if CFAN_TEMP_CPU_BFS
		CHECK(access(CFAN_CPU_BFS_PATH, F_OK) == -1, "CPU counter file removed");
#endif
		CHECK(access(CFAN_PATH, F_OK) == -1, "runtime dir removed");
		c_mode_cleanup();
	}
}
