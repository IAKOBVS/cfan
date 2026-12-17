/* spec_c_putchar */
static void
contract_c_putchar(void)
{
	{
		fixture_reset();
		CHECK(c_putchar(fan_enable_paths[0], 0, PWM_ENABLE_MANUAL) == 0, "putchar success");
		char buf[8];
		CHECK(read_file(fan_enable_paths[0], buf, sizeof(buf)) >= 1 && buf[0] == '1',
		      "putchar content");
	}
	{
		CHECK(c_putchar("/tmp/opencode/no-such-dir/file", 0, '2') == -1, "putchar bad path");
	}
	{
		CHECK(c_putchar("/dev/full", 0, '1') == -1, "putchar write failure");
	}
}
