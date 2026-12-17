static void
child_cfan_print_main(void)
{
	fixture_reset();
	ensure_runtime();
	write_file(CFAN_PATH "/" CFAN_FILE_CURVE, "high\n", 5);
	(void)cfan_print_main();
}

/* spec_main_cfan_print */
static void
contract_main(void)
{
	{
		char *out = NULL;
		size_t len = 0;
		int status = capture_child(child_cfan_print_main, STDOUT_FILENO, &out, &len);
		EXPECT_EXIT(status, 0, "cfan-print main exits success");
		CHECK(out != NULL && len > 1000 && strstr(out, "0c ") != NULL,
		      "cfan-print main prints curve");
		free(out);
	}
}
