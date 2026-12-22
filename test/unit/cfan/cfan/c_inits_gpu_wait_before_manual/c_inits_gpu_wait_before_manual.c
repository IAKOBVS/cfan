static int gpu_wait_saw_manual;

static void
gpu_wait_sleep_hook(void)
{
	char buf[8];
	if (read_file(fan_enable_paths[0], buf, sizeof(buf)) >= 1
	    && buf[0] == PWM_ENABLE_MANUAL)
		gpu_wait_saw_manual = 1;
	/* Stop the retry loop after the first observed sleep. */
	c_sig_caught = 1;
}

/* spec_c_inits */
static void
contract_c_inits_gpu_wait_before_manual(void)
{
	fixture_reset();
	gpu_wait_saw_manual = 0;
	bfs_reader_close(&c_gpu_bfs_reader);
	unlink_if_possible(CFAN_GPU_BFS_PATH);
	/* Open succeeds but the counter read fails, so c_gpu_bfs_init retries
	 * with a sleep - the point where fans used to be held manual. */
	write_file(CFAN_GPU_BFS_PATH, "x", 1);
	wrap_nanosleep_mode = 1;
	wrap_nanosleep_hook = gpu_wait_sleep_hook;
	c_inits();
	wrap_nanosleep_hook = NULL;
	wrap_nanosleep_mode = 0;
	CHECK(!gpu_wait_saw_manual,
	      "GPU wait completes before fans switch to manual");
}
