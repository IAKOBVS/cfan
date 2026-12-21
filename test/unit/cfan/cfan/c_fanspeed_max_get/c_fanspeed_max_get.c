static void
child_fanspeed_max_fail(void)
{
	fixture_reset();
	c_table_fans[0] = "/tmp/opencode/cfan-fixture/no-such-file";
	(void)c_fanspeed_max_get();
}

static void
child_fanspeed_max_empty(void)
{
	fixture_reset();
	write_file(fan_paths[0], "", 0);
	errno = 0;
	(void)c_fanspeed_max_get();
}

static void
child_fanspeed_max_null(void)
{
	fixture_reset();
	c_table_fans[0] = NULL;
	(void)c_fanspeed_max_get();
}

/* spec_c_fanspeed_max_get */
static void
contract_c_fanspeed_max_get(void)
{
	{
		/* spec_c_fanspeed_max_get */
		fixture_reset();
		write_file(fan_paths[0], "77\n", 3);
		if (LEN(c_table_fans) > 1)
			write_file(fan_paths[1], "123\n", 4);
		CHECK(c_fanspeed_max_get() == (LEN(c_table_fans) > 1 ? 123 : 77),
		      "fanspeed max across fans");
	}
	{
		EXPECT_ABORT(run_child(child_fanspeed_max_fail), "fanspeed max read failure terminates");
		EXPECT_ABORT(run_child(child_fanspeed_max_empty), "fanspeed max empty file terminates");
		EXPECT_ABORT(run_child(child_fanspeed_max_null), "null fan path terminates");
	}
}
