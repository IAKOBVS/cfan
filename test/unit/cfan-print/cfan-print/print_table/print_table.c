static unsigned char print_test_table[120];

static void
call_print_table(void)
{
	print_table(print_test_table);
}

/* spec_print_table_cfan_print */
static void
contract_print_table(void)
{
	{
		fixture_reset();
		memset(print_test_table, 0, sizeof(print_test_table));
		print_test_table[0] = 255;
		size_t len = 0;
		char *out = capture_output(call_print_table, &len);
		CHECK(out != NULL, "print_table capture");
		CHECK(out && strstr(out, "0c ") && strstr(out, "119c ") && strstr(out, "x 100%"),
		      "print_table renders full-scale marker and rows");
		free(out);
	}
	{
		fixture_reset();
		memset(print_test_table, 0, sizeof(print_test_table));
		size_t len = 0;
		char *out = capture_output(call_print_table, &len);
		CHECK(out && strstr(out, " 0%") && len > 1000, "print_table zero curve output");
		free(out);
	}
	{
		fixture_reset();
		memset(print_test_table, 128, sizeof(print_test_table));
		size_t len = 0;
		char *out = capture_output(call_print_table, &len);
		CHECK(out && strstr(out, "x 50%") && strstr(out, "x 51%") == NULL,
		      "print_table mid-scale marker");
		free(out);
	}
}
