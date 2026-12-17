/* spec_c_pwrite_full */
static void
contract_c_pwrite_full(void)
{
	{
		FILE *f = tmpfile();
		if (!f) { fail("tmpfile"); return; }
		const char src[] = "1234567";
		ssize_t n = c_pwrite_full(fileno(f), src, sizeof(src) - 1, 0);
		off_t sz = lseek(fileno(f), 0, SEEK_END);
		char dst[sizeof(src)] = "";
		ssize_t rn = pread(fileno(f), dst, sizeof(src) - 1, 0);
		fclose(f);
		if (n != (ssize_t)(sizeof(src) - 1) || sz != (off_t)(sizeof(src) - 1)
		    || rn != (ssize_t)(sizeof(src) - 1) || strcmp(dst, src) != 0)
			fail("pwrite full");
	}
	{
		if (c_pwrite_full(-1, "x", 1, 0) != -1) fail("pwrite full bad fd");
	}
	{
		int fd = open("/dev/null", O_WRONLY);
		if (fd < 0) { fail("open"); return; }
		if (c_pwrite_full(fd, "", 0, 0) != 0) fail("pwrite zero");
		close(fd);
	}
	{
		int fd = open(fan_paths[0], O_RDWR | O_TRUNC);
		if (fd == -1) { fail("open"); return; }
		CHECK(lseek(fd, 5, SEEK_SET) == 5, "lseek setup");
		ssize_t n = c_pwrite_full(fd, "77\n", 3, 0);
		CHECK(n == 3 && lseek(fd, 0, SEEK_CUR) == 5, "pwrite full offset unchanged");
		char buf[16];
		CHECK(read_file(fan_paths[0], buf, sizeof(buf)) == 3 && !strcmp(buf, "77\n"),
		      "pwrite full offset content");
		close(fd);
	}
	{
		int fd = open(fan_paths[0], O_RDWR | O_TRUNC);
		if (fd == -1) { fail("open"); return; }
		inject_pwrite_mode = 1;
		ssize_t n = c_pwrite_full(fd, "88\n", 3, 0);
		inject_pwrite_mode = 0;
		CHECK(n == 3, "pwrite full EINTR retry return");
		char buf[16];
		CHECK(read_file(fan_paths[0], buf, sizeof(buf)) == 3 && !strcmp(buf, "88\n"),
		      "pwrite full EINTR retry content");
		close(fd);
	}
	{
		int fd = open(fan_paths[0], O_RDWR | O_TRUNC);
		if (fd == -1) { fail("open"); return; }
		inject_pwrite_mode = 3;
		ssize_t n = c_pwrite_full(fd, "99\n", 3, 0);
		inject_pwrite_mode = 0;
		CHECK(n == 3, "pwrite full short write retry return");
		char buf[16];
		CHECK(read_file(fan_paths[0], buf, sizeof(buf)) == 3 && !strcmp(buf, "99\n"),
		      "pwrite full short write retry content");
		close(fd);
	}
	{
		int fd = open(fan_paths[0], O_RDWR | O_TRUNC);
		if (fd == -1) { fail("open"); return; }
		inject_pwrite_mode = 2;
		ssize_t n = c_pwrite_full(fd, "99\n", 3, 0);
		inject_pwrite_mode = 0;
		CHECK(n == -1, "pwrite returning 0 must fail");
		close(fd);
	}
}
