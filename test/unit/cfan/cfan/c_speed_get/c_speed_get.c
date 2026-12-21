static unsigned char test_curve[120 + 1024];

static void
child_speed_get_null_curve(void)
{
	fixture_reset();
	temptospeed = NULL;
	(void)c_speed_get(0);
}

/* spec_c_speed_get */
static void
contract_c_speed_get(void)
{
	{
		fixture_reset();
		for (unsigned int i = 0; i < 120; ++i)
			test_curve[i] = (unsigned char)((i * 2) & 0xff);
		memset(test_curve + 120, 0xAA, sizeof(test_curve) - 120);
		temptospeed = test_curve;
		CHECK(c_speed_get(55) == 110, "speed selected from active curve");
		CHECK(c_speed_get(0) == 0 && c_speed_get(119) == 238, "curve endpoints");
		CHECK(c_speed_get(120) == test_curve[119], "first out-of-range temp clamps");
		CHECK(c_speed_get(999) == test_curve[119], "malformed temp clamps to last entry");
	}
	{
		EXPECT_ABORT(run_child(child_speed_get_null_curve), "null curve terminates");
	}
}
