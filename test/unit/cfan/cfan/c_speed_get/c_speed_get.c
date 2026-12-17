static unsigned char test_curve[120];

/* spec_c_speed_get */
static void
contract_c_speed_get(void)
{
	{
		fixture_reset();
		for (unsigned int i = 0; i < LEN(test_curve); ++i)
			test_curve[i] = (unsigned char)((i * 2) & 0xff);
		temptospeed = test_curve;
		CHECK(c_speed_get(55) == 110, "speed selected from active curve");
		CHECK(c_speed_get(0) == 0 && c_speed_get(119) == 238, "curve endpoints");
	}
}
