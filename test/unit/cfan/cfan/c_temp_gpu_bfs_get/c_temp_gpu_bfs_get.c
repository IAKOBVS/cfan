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
	CHECK(c_temp_gpu_bfs_get() == (unsigned int)-1,
	      "missing counter is a non-blocking failure");
	bfs_counter_set(CFAN_GPU_BFS_PATH, 45);
	CHECK(c_temp_gpu_bfs_get() == 45, "reads whole degrees Celsius");
	bfs_counter_set(CFAN_GPU_BFS_PATH, -1);
	CHECK(c_temp_gpu_bfs_get() == (unsigned int)-1, "negative value rejected");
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
