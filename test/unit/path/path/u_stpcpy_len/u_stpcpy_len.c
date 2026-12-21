/* spec_u_stpcpy_len */
static void
contract_u_stpcpy_len(void)
{
	{
		char dst[16];
		char *end = u_stpcpy_len(dst, "abc", 3);
		CHECK(end == dst + 3 && !memcmp(dst, "abc", 3) && dst[3] == '\0',
		      "u_stpcpy_len copies bytes and appends NUL");
	}
	{
		char dst[4] = {'x', 'x', 'x', 'x'};
		char *end = u_stpcpy_len(dst, "abc", 0);
		CHECK(end == dst && dst[0] == '\0', "u_stpcpy_len zero length writes NUL");
	}
	{
		char dst[8];
		memset(dst, 'x', sizeof dst);
		char *end = u_stpcpy_len(dst, "ab\0cd", 5);
		CHECK(end == dst + 5 && !memcmp(dst, "ab\0cd", 5) && dst[5] == '\0',
		      "u_stpcpy_len copies embedded NUL and terminates at dst+n");
	}
}
