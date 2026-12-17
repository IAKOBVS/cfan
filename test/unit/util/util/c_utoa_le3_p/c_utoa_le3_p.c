/* spec_c_utoa_le3_p */
static void
contract_c_utoa_le3_p(void)
{
	{
		/* spec_c_utoa_le3_p */
		char buf[4] = {0}, buf2[4] = {0}, buf3[4] = {0};
		if (c_utoa_le3_p(0, buf) != buf + 1 || strcmp(buf, "0") != 0) fail("utoa0");
		if (c_utoa_le3_p(5, buf2) != buf2 + 1 || strcmp(buf2, "5") != 0) fail("5");
		if (c_utoa_le3_p(9, buf3) != buf3 + 1 || strcmp(buf3, "9") != 0) fail("9");
	}
	{
		char buf[4] = {0}, buf2[4] = {0}, buf3[4] = {0};
		if (c_utoa_le3_p(10, buf) != buf + 2 || strcmp(buf, "10") != 0) fail("10");
		if (c_utoa_le3_p(51, buf2) != buf2 + 2 || strcmp(buf2, "51") != 0) fail("51");
		if (c_utoa_le3_p(99, buf3) != buf3 + 2 || strcmp(buf3, "99") != 0) fail("99");
	}
	{
		char buf[4] = {0}, buf2[4] = {0}, buf3[4] = {0};
		if (c_utoa_le3_p(100, buf) != buf + 3 || strcmp(buf, "100") != 0) fail("100");
		if (c_utoa_le3_p(200, buf2) != buf2 + 3 || strcmp(buf2, "200") != 0) fail("200");
		if (c_utoa_le3_p(255, buf3) != buf3 + 3 || strcmp(buf3, "255") != 0) fail("255");
	}
	{
		char b[4] = {0};
		char *e = c_utoa_le3_p(0, b);
		if (e != b + 1 || b[0] != '0') fail("edge0");
		e = c_utoa_le3_p(999, b);
		if (e != b + 3 || memcmp(b, "999", 3) != 0) fail("999");
	}
}
