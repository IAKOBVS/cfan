/* spec_c_read_line_at */
static void
contract_c_read_line_at(void)
{
	{
		FILE *f = tmpfile();
		if (!f) { fail("tmpfile"); return; }
		fwrite("55000\n", 1, 6, f); fflush(f);
		char b1[16], b2[16];
		ssize_t n1 = c_read_line_at(fileno(f), b1, sizeof(b1), 0);
		ssize_t n2 = c_read_line_at(fileno(f), b2, sizeof(b2), 0);
		fclose(f);
		if (n1 != 5 || n2 != 5 || strcmp(b1, "55000") != 0 || strcmp(b2, "55000") != 0)
			fail("read line at rewind");
	}
	{
		FILE *f = tmpfile();
		if (!f) { fail("tmpfile"); return; }
		char buf[8] = "x";
		CHECK(c_read_line_at(fileno(f), buf, sizeof(buf), 0) == 0 && buf[0] == '\0',
		      "empty file -> 0 and empty string");
		fclose(f);
	}
	{
		int fd = open(temp_paths[0], O_WRONLY);
		if (fd == -1) { fail("open"); return; }
		char buf[8];
		CHECK(c_read_line_at(fd, buf, sizeof(buf), 0) == -1, "unreadable fd -> -1");
		close(fd);
	}
	{
		char b[8];
		if (c_read_line_at(-1, b, sizeof b, 0) != -1) fail("read line at bad fd");
	}
	{
		int fd = open(temp_paths[0], O_RDONLY);
		if (fd == -1) { fail("open"); return; }
		char buf[8];
		CHECK(c_read_line_at(fd, buf, 0, 0) == -1, "read line at cap 0");
		close(fd);
	}
	{
		int fd = open(temp_paths[0], O_RDONLY);
		if (fd == -1) { fail("open"); return; }
		CHECK(lseek(fd, 3, SEEK_SET) == 3, "lseek setup");
		char buf[16];
		CHECK(c_read_line_at(fd, buf, sizeof(buf), 0) == 5, "read line at content");
		CHECK(lseek(fd, 0, SEEK_CUR) == 3, "read line at offset unchanged");
		close(fd);
	}
	{
		int fd = open(temp_paths[0], O_RDONLY);
		if (fd == -1) { fail("open"); return; }
		char buf[16];
		inject_pread_eintr = 1;
		ssize_t n = c_read_line_at(fd, buf, sizeof(buf), 0);
		inject_pread_eintr = 0;
		CHECK(n == 5 && !strcmp(buf, "55000"), "read line at EINTR retry");
		close(fd);
	}
}
