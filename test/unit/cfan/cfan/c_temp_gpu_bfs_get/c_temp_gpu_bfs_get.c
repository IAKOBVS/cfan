static void
child_temp_gpu_bfs_get_uninitialised(void)
{
	fixture_reset();
	c_gpu_bfs_reader.map.path[0] = '\0';
	(void)c_temp_gpu_bfs_get();
}

/* spec_c_temp_gpu_bfs_get */
static void
contract_c_temp_gpu_bfs_get(void)
{
	fixture_reset();
	/* A full-size counter with a bad magic is rejected, not misread. */
	bfs_counter_set(CFAN_GPU_BFS_PATH, 45);
	{
		int fd = open(CFAN_GPU_BFS_PATH, O_WRONLY);
		uint64_t bad_magic = 0;
		CHECK(fd != -1, "corrupt fixture open");
		if (fd != -1) {
			CHECK(pwrite(fd, &bad_magic, sizeof bad_magic, 0) ==
			      (ssize_t)sizeof bad_magic, "corrupt fixture write");
			close(fd);
		}
	}
	CHECK(c_temp_gpu_bfs_get() == (unsigned int)-1, "bad magic counter rejected");
	/* A truncated counter (wrong size) is rejected as well. */
	CHECK(truncate(CFAN_GPU_BFS_PATH, 3) == 0, "truncate fixture");
	CHECK(c_temp_gpu_bfs_get() == (unsigned int)-1, "truncated counter rejected");
	(void)unlink(CFAN_GPU_BFS_PATH);
	CHECK(c_temp_gpu_bfs_get() == (unsigned int)-1,
	      "missing counter is a non-blocking failure");
	bfs_counter_set(CFAN_GPU_BFS_PATH, 45);
	CHECK(c_temp_gpu_bfs_get() == 45, "reads whole degrees Celsius");
	bfs_counter_poke(CFAN_GPU_BFS_PATH, UINT32_MAX);
	CHECK(c_temp_gpu_bfs_get() == (unsigned int)-1, "negative value rejected");
	{
		bfs_writer_ty writer = {0};
		if (bfs_writer_open(&writer, CFAN_GPU_BFS_PATH) == 0) {
			CHECK(bfs_write(&writer, -1) == -ERANGE,
			      "negative value rejected by bfs_write");
			bfs_writer_close(&writer);
		} else {
			fail("writer open for negative value check");
		}
	}
	bfs_counter_set(CFAN_GPU_BFS_PATH, (int64_t)LEN(c_table_temptospeed_med));
	CHECK(c_temp_gpu_bfs_get() == (unsigned int)-1, "out-of-range value rejected");
	bfs_counter_set(CFAN_GPU_BFS_PATH, 119);
	CHECK(c_temp_gpu_bfs_get() == 119, "last curve index accepted");
	bfs_counter_set(CFAN_GPU_BFS_PATH, 0);
	CHECK(c_temp_gpu_bfs_get() == 0, "zero degrees accepted");
	/* Heartbeat: an unchanged seq is tolerated for a few ticks, then stale. */
	bfs_counter_set(CFAN_GPU_BFS_PATH, 47);
	CHECK(c_temp_gpu_bfs_get() == 47, "fresh heartbeat");
	for (unsigned int i = 1; i < CFAN_GPU_BFS_STALE_TICKS; ++i)
		CHECK(c_temp_gpu_bfs_get() == 47, "heartbeat within grace");
	CHECK(c_temp_gpu_bfs_get() == (unsigned int)-1, "stale heartbeat rejected");
	bfs_counter_set(CFAN_GPU_BFS_PATH, 48);
	CHECK(c_temp_gpu_bfs_get() == 48, "heartbeat recovers on a new write");
	EXPECT_ABORT(run_child(child_temp_gpu_bfs_get_uninitialised),
	             "uninitialised GPU reader terminates");
}
