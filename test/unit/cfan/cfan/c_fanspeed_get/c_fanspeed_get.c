static void
child_fanspeed_get_null(void)
{
	(void)c_fanspeed_get(NULL);
}

/* spec_c_fanspeed_get */
static void
contract_c_fanspeed_get(void)
{
	{
		fixture_reset();
		write_file(fan_paths[0], "123\n", 4);
		CHECK(c_fanspeed_get(fan_paths[0]) == 123, "fanspeed parse");
	}
	{
		CHECK(c_fanspeed_get("/tmp/opencode/cfan-fixture/no-such-file") == (unsigned int)-1,
		      "fanspeed missing file");
	}
	{
		EXPECT_ABORT(run_child(child_fanspeed_get_null), "null filename terminates");
	}
}
