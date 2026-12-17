/* spec_c_atou_le3 */
static void
contract_c_atou_le3(void)
{
	{
		if (c_atou_le3("0", 1) != 0) fail("atou0");
		if (c_atou_le3("5", 1) != 5) fail("5");
		if (c_atou_le3("9", 1) != 9) fail("9");
	}
	{
		if (c_atou_le3("10", 2) != 10) fail("10");
		if (c_atou_le3("51", 2) != 51) fail("51");
		if (c_atou_le3("99", 2) != 99) fail("99");
	}
	{
		if (c_atou_le3("100", 3) != 100) fail("100");
		if (c_atou_le3("200", 3) != 200) fail("200");
		if (c_atou_le3("255", 3) != 255) fail("255");
	}
	{
		if (c_atou_le3("000", 3) != 0 || c_atou_le3("999", 3) != 999) fail("atou bounds");
	}
}
