/* spec_curve_interpolate */
static void
contract_curve_interpolate(void)
{
	{
		unsigned char table[120] = {0};
		curve_interpolate(table, (int)LEN(table), points_med);
		CHECK(table[0] == (unsigned char)TO_PWM(20)
		      && table[45] == (unsigned char)TO_PWM(20), "lower curve clamp");
		CHECK(table[60] == 255 && table[70] == 255,
		      "computed speeds above 255 clamp during interpolation");
		CHECK(table[82] == (unsigned char)TO_PWM(100)
		      && table[119] == (unsigned char)TO_PWM(100), "upper curve clamp");
	}
	{
		unsigned char table[8];
		memset(table, 0xff, sizeof(table));
		int *empty[] = {NULL};
		curve_interpolate(table, (int)LEN(table), empty);
		for (unsigned int i = 0; i < LEN(table); ++i)
			CHECK(table[i] == 0, "empty point list yields zero curve");
	}
	{
		unsigned char table[8] = {0};
		int single_a[] = {5, 77};
		int *single[] = {single_a, NULL};
		curve_interpolate(table, (int)LEN(table), single);
		for (unsigned int i = 0; i < LEN(table); ++i)
			CHECK(table[i] == 77, "single point yields constant curve");
	}
	{
		unsigned char table[8] = {0};
		int first[] = {5, 10};
		int second[] = {5, 20};
		int third[] = {10, 30};
		int *points[] = {first, second, third, NULL};
		curve_interpolate(table, (int)LEN(table), points);
		CHECK(table[6] == 22, "duplicate temperature uses next distinct point");
	}
	{
		unsigned char table[16] = {0};
		int first[] = {0, 0};
		int second[] = {10, 100};
		int *points[] = {first, second, NULL};
		curve_interpolate(table, (int)LEN(table), points);
		CHECK(table[0] == 0 && table[5] == 50 && table[9] == 90,
		      "linear interpolation between adjacent points");
		CHECK(table[10] == 100 && table[15] == 100, "upper endpoint and clamp");
	}
	{
		unsigned char low_table[16] = {0};
		int low_first[] = {0, -100};
		int low_second[] = {10, 100};
		int *low_points[] = {low_first, low_second, NULL};
		curve_interpolate(low_table, (int)LEN(low_table), low_points);
		CHECK(low_table[0] == (unsigned char)-100, "endpoint speed is not clamped");
		CHECK(low_table[1] == 0, "computed negative speed clamps to zero");

		unsigned char high_table[16] = {0};
		int high_first[] = {0, 200};
		int high_second[] = {10, 500};
		int *high_points[] = {high_first, high_second, NULL};
		curve_interpolate(high_table, (int)LEN(high_table), high_points);
		CHECK(high_table[9] == 255, "computed overspeed clamps to 255");
		CHECK(high_table[10] == (unsigned char)500, "endpoint speed wraps to unsigned char");
	}
}
