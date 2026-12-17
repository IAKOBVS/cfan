static void
child_exit(void)
{
	setup_cleanup_state();
	c_exit(42);
}

/* spec_c_exit */
static void
contract_c_exit(void)
{
	{
		int status = run_child(child_exit);
		EXPECT_ABORT(status, "c_exit aborts regardless of status argument");
		char buf[16];
		CHECK(read_file(fan_enable_paths[0], buf, sizeof(buf)) >= 1
		      && buf[0] == PWM_ENABLE_AUTO, "c_exit restores auto mode");
	}
}
