static unsigned int init_sleeps;

static void
count_init_sleep(void)
{
	++init_sleeps;
}

/* spec_c_gpu_bfs_init */
static void
contract_c_gpu_bfs_init(void)
{
	fixture_reset();
	/* No nvspeed: ten attempts, nine sleeps, then cfan continues. */
	bfs_reader_close(&c_gpu_bfs_reader);
	(void)unlink(CFAN_GPU_BFS_PATH);
	init_sleeps = 0;
	wrap_nanosleep_mode = 1;
	wrap_nanosleep_hook = count_init_sleep;
	c_gpu_bfs_init();
	wrap_nanosleep_hook = NULL;
	wrap_nanosleep_mode = 0;
	CHECK(init_sleeps == 9, "init waits ten attempts for nvspeed");
	CHECK(c_temp_gpu_bfs_get() == (unsigned int)-1, "no GPU source after the wait");
	/* nvspeed already running: no sleep at all. */
	bfs_reader_close(&c_gpu_bfs_reader);
	bfs_counter_set(CFAN_GPU_BFS_PATH, 42);
	init_sleeps = 0;
	wrap_nanosleep_mode = 1;
	wrap_nanosleep_hook = count_init_sleep;
	c_gpu_bfs_init();
	wrap_nanosleep_hook = NULL;
	wrap_nanosleep_mode = 0;
	CHECK(init_sleeps == 0, "init returns immediately when nvspeed is available");
	CHECK(c_temp_gpu_bfs_get() == 42, "init attaches the counter");
	/* A pending shutdown signal stops the startup wait immediately. */
	bfs_reader_close(&c_gpu_bfs_reader);
	(void)unlink(CFAN_GPU_BFS_PATH);
	init_sleeps = 0;
	c_sig_caught = 1;
	wrap_nanosleep_mode = 1;
	wrap_nanosleep_hook = count_init_sleep;
	c_gpu_bfs_init();
	wrap_nanosleep_hook = NULL;
	wrap_nanosleep_mode = 0;
	c_sig_caught = 0;
	CHECK(init_sleeps == 0, "init stops waiting when a signal is caught");
}
