static void
child_puts_len_null_filename(void)
{
	(void)c_puts_len(NULL, 0, "", 0, 0);
}

static void
child_puts_len_null_buf(void)
{
	(void)c_puts_len("/tmp/opencode/cfan-fixture/puts-null", O_CREAT | O_TRUNC, NULL, 1, 0644);
}

/* spec_c_puts_len */
static void
contract_c_puts_len(void)
{
	{
		fixture_reset();
		const char *target = "/tmp/opencode/cfan-fixture/puts-test";
		unlink_if_possible(target);
		CHECK(c_puts_len(target, O_CREAT | O_EXCL, "abc", 3, 0644) == 0, "puts len create");
		char buf[16];
		CHECK(read_file(target, buf, sizeof(buf)) == 3 && !strcmp(buf, "abc"), "puts len content");
		struct stat st;
		CHECK(stat(target, &st) == 0 && (st.st_mode & 0777) == 0644, "puts len mode");
		unlink_if_possible(target);
	}
	{
		fixture_reset();
		const char *target = "/tmp/opencode/cfan-fixture/puts-excl";
		unlink_if_possible(target);
		write_file(target, "x", 1);
		CHECK(c_puts_len(target, O_CREAT | O_EXCL, "y", 1, 0644) == -1,
		      "puts len exclusive create fails when file exists");
		unlink_if_possible(target);
	}
	{
		CHECK(c_puts_len("/tmp/opencode/no-such-dir/file", O_CREAT, "x", 1, 0644) == -1,
		      "puts len missing directory");
	}
	{
		CHECK(c_puts_len("/dev/full", O_TRUNC, "x", 1, 0) == -1,
		      "puts len short write failure");
	}
	{
		fixture_reset();
		const char *target = "/tmp/opencode/cfan-fixture/puts-zero";
		unlink_if_possible(target);
		CHECK(c_puts_len(target, O_CREAT | O_TRUNC, "", 0, 0644) == 0, "puts len zero length");
		struct stat st;
		CHECK(stat(target, &st) == 0 && st.st_size == 0, "puts len empty file");
		unlink_if_possible(target);
	}
	{
		fixture_reset();
		const char *target = "/tmp/opencode/cfan-fixture/puts-close";
		unlink_if_possible(target);
		wrap_close_fail_left = 1;
		CHECK(c_puts_len(target, O_CREAT | O_TRUNC, "x", 1, 0644) == -1,
		      "puts len close failure");
		clear_wrappers();
		unlink_if_possible(target);
	}
	{
		fixture_reset();
		const char *target = "/tmp/opencode/cfan-fixture/puts-null-zero";
		unlink_if_possible(target);
		CHECK(c_puts_len(target, O_CREAT | O_TRUNC, NULL, 0, 0644) == 0,
		      "puts len null buffer with zero length");
		unlink_if_possible(target);
	}
	{
		EXPECT_ABORT(run_child(child_puts_len_null_filename), "null filename terminates");
		EXPECT_ABORT(run_child(child_puts_len_null_buf), "null buffer with length terminates");
	}
}
