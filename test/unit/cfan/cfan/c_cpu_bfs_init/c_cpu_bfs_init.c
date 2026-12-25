/* spec_c_cpu_bfs_init spec_config_cpu_temp */
static void
contract_c_cpu_bfs_init(void)
{
	fixture_reset();
	CHECK(strcmp(c_cpu_bfs_writer.map.path, CFAN_CPU_BFS_PATH) == 0,
	      "CPU writer records configured counter path");
	c_cpu_bfs_init();
	CHECK(strcmp(c_cpu_bfs_writer.map.path, CFAN_CPU_BFS_PATH) == 0,
	      "CPU writer init is idempotent on an open handle");
}
