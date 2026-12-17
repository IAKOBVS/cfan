/* spec_c_gpu_bfs_init */
static void
contract_c_gpu_bfs_init(void)
{
	fixture_reset();
	bfs_counter_set(CFAN_GPU_BFS_PATH, 42);
	c_gpu_bfs_init();
	CHECK(c_temp_gpu_bfs_get() == 42, "init prepares the binaryfs reader");
}
