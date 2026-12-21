static void
child_temp_fd_get_bad_fd(void)
{
	(void)c_temp_fd_get(-2);
}

/* spec_c_temp_fd_get */
static void
contract_c_temp_fd_get(void)
{
	{
		FILE *f = tmpfile();
		if (!f) { fail("tmpfile"); return; }
		fwrite("55000\n", 1, 6, f); fflush(f);
		unsigned int result = c_temp_fd_get(fileno(f));
		fclose(f);
		if (result != 55) fail("55000 -> 55");
	}
	{
		FILE *f = tmpfile();
		if (!f) { fail("tmpfile"); return; }
		fwrite("55000", 1, 5, f); fflush(f);
		unsigned int result = c_temp_fd_get(fileno(f));
		fclose(f);
		if (result != 55) fail("55000 no newline -> 55");
	}
	{
		FILE *f = tmpfile();
		if (!f) { fail("tmpfile"); return; }
		fwrite("100000\n", 1, 7, f); fflush(f);
		unsigned int result = c_temp_fd_get(fileno(f));
		fclose(f);
		if (result != 100) fail("100000 -> 100");
	}
	{
		FILE *f = tmpfile();
		if (!f) { fail("tmpfile"); return; }
		fwrite("00000\n", 1, 6, f); fflush(f);
		unsigned int result = c_temp_fd_get(fileno(f));
		fclose(f);
		if (result != 0) fail("00000 -> 0");
	}
	{
		FILE *f = tmpfile();
		if (!f) { fail("tmpfile"); return; }
		fwrite("55000\n", 1, 6, f); fflush(f);
		inject_pread_eintr = 1;
		unsigned int result = c_temp_fd_get(fileno(f));
		inject_pread_eintr = 0;
		fclose(f);
		if (result != 55) fail("EINTR retried -> 55");
	}
	{
		int fd = open(temp_paths[0], O_WRONLY);
		if (fd == -1) { fail("open"); return; }
		unsigned int result = c_temp_fd_get(fd);
		close(fd);
		if (result != (unsigned int)-1) fail("unreadable fd -> -1");
	}
	{
		if (c_temp_fd_get(-1) != (unsigned int)-1) fail("bad fd -> -1");
	}
	{
		FILE *f = tmpfile();
		if (!f) { fail("tmpfile"); return; }
		fwrite("55", 1, 2, f); fflush(f);
		if (c_temp_fd_get(fileno(f)) != (unsigned int)-1) fail("short temp data -> -1");
		fclose(f);
	}
	{
		FILE *f = tmpfile();
		if (!f) { fail("tmpfile"); return; }
		if (c_temp_fd_get(fileno(f)) != (unsigned int)-1) fail("empty temp file -> -1");
		fclose(f);
	}
	{
		EXPECT_ABORT(run_child(child_temp_fd_get_bad_fd), "fd below the sentinel terminates");
	}
}
