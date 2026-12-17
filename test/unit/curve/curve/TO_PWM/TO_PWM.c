/* spec_TO_PWM */
static void
contract_TO_PWM(void)
{
	{
		CHECK(TO_PWM(20) == 510 && TO_PWM(100) == 2550 && TO_PWM(0) == 0,
		      "TO_PWM scales by 25.5");
	}
}
