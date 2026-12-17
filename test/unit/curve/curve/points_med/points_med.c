/* spec_points_med */
static void
contract_points_med(void)
{
	{
		CHECK(points_med[0][0] == 45 && points_med[0][1] == TO_PWM(20),
		      "first medium curve point");
		CHECK(points_med[3][0] == 82 && points_med[3][1] == TO_PWM(100),
		      "last medium curve point");
		CHECK(points_med[4] == NULL, "points_med terminator");
	}
}
