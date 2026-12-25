#if CFAN_TEMP_CPU_BFS
static int
read_cpu_bfs_counter(int64_t *value, uint64_t *seq)
{
	bfs_reader_ty reader = {0};
	if (bfs_reader_open(&reader, CFAN_CPU_BFS_PATH) != 0)
		return 0;
	const bool ok = bfs_read_weak_seq(&reader, value, seq);
	bfs_reader_close(&reader);
	return ok;
}
#endif

/* spec_c_temp_sysfs_max_get spec_c_temp_cpu_bfs_write */
static void
child_temp_sysfs_max_bad_fd(void)
{
	fixture_reset();
	c_temp_fds[0] = -2;
	(void)c_temp_sysfs_max_get();
}

/* spec_c_temp_sysfs_max_get */
static void
contract_c_temp_sysfs_max_get(void)
{
	{
		/* spec_c_temp_sysfs_max_get */
		fixture_reset();
		c_temp_fds[0] = open(temp_paths[0], O_RDONLY);
		if (LEN(c_temp_fds) > 1)
			c_temp_fds[1] = open(sysfs_resolved_path, O_RDONLY);
		CHECK(c_temp_sysfs_max_get() == (LEN(c_temp_fds) > 1 ? 72 : 55),
		      "sysfs max across available sensors");
	}
	{
		fixture_reset();
		CHECK(c_temp_sysfs_max_get() == (unsigned int)-1, "all sysfs sensors failed");
	}
	{
		fixture_reset();
		c_temp_fds[0] = open(temp_paths[0], O_RDONLY);
		if (LEN(c_temp_fds) > 1)
			c_temp_fds[1] = -1;
		CHECK(c_temp_sysfs_max_get() == 55, "one failed sysfs sensor is skipped");
	}
	{
		fixture_reset();
		write_file(temp_paths[0], "55\n", 3);
		c_temp_fds[0] = open(temp_paths[0], O_RDONLY);
		for (unsigned int i = 1; i < LEN(c_temp_fds); ++i)
			c_temp_fds[i] = -1;
		CHECK(c_temp_sysfs_max_get() == (unsigned int)-1, "malformed sensor data is skipped");
	}
	{
		fixture_reset();
		write_file(temp_paths[0], "100000\n", 7);
		c_temp_fds[0] = open(temp_paths[0], O_RDONLY);
		for (unsigned int i = 1; i < LEN(c_temp_fds); ++i)
			c_temp_fds[i] = -1;
		CHECK(c_temp_sysfs_max_get() == 100, "four-digit millidegree value is parsed");
	}
	{
		EXPECT_ABORT(run_child(child_temp_sysfs_max_bad_fd),
		             "fd below the sentinel terminates");
	}
#if CFAN_TEMP_CPU_BFS
	{
		fixture_reset();
		ensure_runtime();
		write_file(temp_paths[0], "61000\n", 6);
		c_temp_fds[0] = open(temp_paths[0], O_RDONLY);
		CHECK(c_temp_sysfs_max_get() == 61, "CPU sensor value read");
		int64_t value = -1;
		uint64_t seq1 = 0;
		uint64_t seq2 = 0;
		CHECK(read_cpu_bfs_counter(&value, &seq1) && value == 61,
		      "CPU temperature published as whole degrees");
		CHECK(c_temp_sysfs_max_get() == 61, "CPU sensor reread");
		CHECK(read_cpu_bfs_counter(&value, &seq2) && value == 61,
		      "unchanged CPU temperature still published");
		CHECK(seq2 != seq1, "publish advances the heartbeat seq");
	}
	if (LEN(c_temp_fds) > 1) {
		fixture_reset();
		ensure_runtime();
		write_file(temp_paths[0], "61000\n", 6);
		write_file(temp_paths[1], "80000\n", 6);
		c_temp_fds[0] = open(temp_paths[0], O_RDONLY);
		c_temp_fds[1] = open(temp_paths[1], O_RDONLY);
		CHECK(c_temp_sysfs_max_get() == 80, "max still covers every sysfs sensor");
		int64_t value = -1;
		uint64_t seq = 0;
		CHECK(read_cpu_bfs_counter(&value, &seq) && value == 61,
		      "published value is only the CPU sensor index");
	}
#endif
}
