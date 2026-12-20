/* spec_c_gets_len */
static void
contract_c_gets_len(void)
{
	{
		fixture_reset();
		char buf[16];
		unsigned int len = sizeof(buf);
		CHECK(c_gets_len(fan_paths[0], buf, &len) == 0, "gets len success");
		CHECK(len == 2 && buf[0] == '5' && buf[1] == '1' && buf[2] == '\0',
		      "gets len content and NUL termination");
	}
	{
		CHECK(c_gets_len("/tmp/opencode/cfan-fixture/no-such-file", (char[8]){0},
		                 (unsigned int[1]){8}) == -1, "gets len missing file");
	}
	{
		fixture_reset();
		write_file(fan_paths[0], "", 0);
		char buf[8];
		unsigned int len = sizeof(buf);
		CHECK(c_gets_len(fan_paths[0], buf, &len) == -1, "gets len empty file");
	}
	{
		fixture_reset();
		write_file(fan_paths[0], "123456789\n", 10);
		char buf[4];
		unsigned int len = sizeof(buf);
		CHECK(c_gets_len(fan_paths[0], buf, &len) == 0, "gets len truncated line");
		CHECK(len == 3 && buf[0] == '1' && buf[1] == '2' && buf[2] == '3',
		      "gets len respects capacity");
	}
	{
		char buf[8];
		unsigned int len = sizeof(buf);
		CHECK(c_gets_len("/tmp/opencode", buf, &len) == -1, "gets len read error");
	}
	{
		fixture_reset();
		char buf[8];
		unsigned int len = sizeof(buf);
		wrap_close_fail_left = 1;
		CHECK(c_gets_len(fan_paths[0], buf, &len) == -1, "gets len close error");
		clear_wrappers();
	}
}
