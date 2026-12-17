static void
child_mode_setup_again(void)
{
	(void)c_mode_setup();
}

/* spec_c_mode_setup */
static void
contract_c_mode_setup(void)
{
	{
		fixture_reset();
		temptospeed = c_table_temptospeed_med;
		c_mode_setup();
		char buf[16];
		CHECK(read_file(CFAN_PATH "/" CFAN_FILE_LOCK, buf, sizeof(buf)) == 0,
		      "lock file created");
		CHECK(read_file(CFAN_PATH "/" CFAN_FILE_CURVE, buf, sizeof(buf)) == 7
		      && !strcmp(buf, "medium\n"), "medium curve file");
		struct stat st;
		CHECK(stat(CFAN_PATH "/" CFAN_FILE_LOCK, &st) == 0 && (st.st_mode & 0777) == 0600,
		      "lock file mode");
		CHECK(stat(CFAN_PATH "/" CFAN_FILE_CURVE, &st) == 0 && (st.st_mode & 0777) == 0644,
		      "curve file mode");
	}
	{
		fixture_reset();
		temptospeed = c_table_temptospeed_high;
		c_mode_setup();
		char buf[16];
		CHECK(read_file(CFAN_PATH "/" CFAN_FILE_CURVE, buf, sizeof(buf)) == 5
		      && !strcmp(buf, "high\n"), "high curve file");
	}
	{
		fixture_reset();
		temptospeed = FAN_CURVE_DEFAULT;
		if (FAN_CURVE_DEFAULT == c_table_temptospeed_med
		    || FAN_CURVE_DEFAULT == c_table_temptospeed_high) {
			c_mode_setup();
			const char *expected =
				FAN_CURVE_DEFAULT == c_table_temptospeed_high ? "high\n" : "medium\n";
			char buf[16];
			CHECK(read_file(CFAN_PATH "/" CFAN_FILE_CURVE, buf, sizeof(buf))
			      == (int)strlen(expected) && !strcmp(buf, expected),
			      "default curve file");
		}
	}
	{
		fixture_reset();
		temptospeed = c_table_temptospeed_med;
		c_mode_setup();
		char *out = NULL;
		size_t len = 0;
		int status = capture_child(child_mode_setup_again, STDERR_FILENO, &out, &len);
		EXPECT_EXIT(status, EXIT_FAILURE, "second instance exits failure");
		CHECK(out != NULL && strstr(out, "another instance") != NULL,
		      "second instance message");
		free(out);
	}
}
