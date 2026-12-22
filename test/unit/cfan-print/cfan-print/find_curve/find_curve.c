static void
child_find_curve_missing(void)
{
	fixture_reset();
	remove_runtime();
	(void)find_curve();
}

static void
child_find_curve_read_fail(void)
{
	fixture_reset();
	ensure_runtime();
	write_file(CFAN_PATH "/" CFAN_FILE_CURVE, "high\n", 5);
	inject_read_err = 1;
	(void)find_curve();
}

static void
child_find_curve_close_fail(void)
{
	fixture_reset();
	ensure_runtime();
	write_file(CFAN_PATH "/" CFAN_FILE_CURVE, "high\n", 5);
	wrap_close_fail_left = 1;
	(void)find_curve();
}

/* spec_find_curve_cfan_print */
static void
contract_find_curve(void)
{
	{
		fixture_reset();
		ensure_runtime();
		write_file(CFAN_PATH "/" CFAN_FILE_CURVE, "medium\n", 7);
		CHECK(find_curve() == c_table_temptospeed_med, "find_curve medium");
		write_file(CFAN_PATH "/" CFAN_FILE_CURVE, "high\n", 5);
		CHECK(find_curve() == c_table_temptospeed_high, "find_curve high");
		write_file(CFAN_PATH "/" CFAN_FILE_CURVE, "unknown\n", 8);
		CHECK(find_curve() == FAN_CURVE_DEFAULT, "find_curve default fallback");
		write_file(CFAN_PATH "/" CFAN_FILE_CURVE, "", 0);
		CHECK(find_curve() == FAN_CURVE_DEFAULT, "find_curve empty file fallback");
	}
	{
		int status = run_child(child_find_curve_missing);
		EXPECT_EXIT(status, EXIT_FAILURE, "find_curve missing file fails");
	}
	{
		EXPECT_EXIT(run_child(child_find_curve_read_fail), EXIT_FAILURE,
		            "find_curve read failure fails");
		EXPECT_EXIT(run_child(child_find_curve_close_fail), EXIT_FAILURE,
		            "find_curve close failure fails");
	}
}
