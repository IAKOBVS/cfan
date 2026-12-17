#define IO_BIG (256 * 1024)

/* spec_c_write_full */
static void
contract_c_write_full(void)
{
	{
		FILE *f = tmpfile();
		if (!f) { fail("tmpfile"); return; }
		char *big = malloc(IO_BIG);
		if (!big) { fclose(f); fail("malloc"); return; }
		memset(big, 'A', IO_BIG);
		ssize_t n = c_write_full(fileno(f), big, IO_BIG);
		off_t sz = lseek(fileno(f), 0, SEEK_END);
		free(big);
		fclose(f);
		if (n != (ssize_t)IO_BIG || sz != (off_t)IO_BIG) fail("write full big");
	}
	{
		int sv[2];
		if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == -1) { fail("socketpair"); return; }
		int sndbuf = 4096;
		(void)setsockopt(sv[0], SOL_SOCKET, SO_SNDBUF, &sndbuf, sizeof(sndbuf));
		pid_t pid = fork();
		if (pid == -1) { fail("fork"); close(sv[0]); close(sv[1]); return; }
		if (pid == 0) {
			close(sv[0]);
			size_t total = 0;
			char rbuf[1024];
			while (total < IO_BIG) {
				ssize_t n = read(sv[1], rbuf, sizeof(rbuf));
				if (n <= 0) break;
				total += (size_t)n;
			}
			close(sv[1]);
			_exit(total == IO_BIG ? 0 : 1);
		}
		close(sv[1]);
		char *big = malloc(IO_BIG);
		if (!big) { close(sv[0]); (void)waitpid(pid, NULL, 0); fail("malloc"); return; }
		memset(big, 'B', IO_BIG);
		ssize_t n = c_write_full(sv[0], big, IO_BIG);
		close(sv[0]);
		free(big);
		int status = 0;
		(void)waitpid(pid, &status, 0);
		if (n != (ssize_t)IO_BIG || !WIFEXITED(status) || WEXITSTATUS(status) != 0)
			fail("write full partial");
	}
	{
		if (c_write_full(-1, "x", 1) != -1) fail("write full bad fd");
	}
	{
		int fd = open(fan_paths[0], O_WRONLY);
		if (fd == -1) { fail("open"); return; }
		CHECK(c_write_full(fd, "", 0) == 0, "write full zero length");
		close(fd);
	}
	{
		int fd = open(fan_paths[0], O_WRONLY | O_TRUNC);
		if (fd == -1) { fail("open"); return; }
		inject_write_mode = 1;
		ssize_t n = c_write_full(fd, "123\n", 4);
		inject_write_mode = 0;
		CHECK(n == 4, "write full EINTR retry return");
		char buf[16];
		CHECK(read_file(fan_paths[0], buf, sizeof(buf)) == 4 && !strcmp(buf, "123\n"),
		      "write full EINTR retry content");
		close(fd);
	}
	{
		int fd = open(fan_paths[0], O_WRONLY | O_TRUNC);
		if (fd == -1) { fail("open"); return; }
		inject_write_mode = 3;
		ssize_t n = c_write_full(fd, "123\n", 4);
		inject_write_mode = 0;
		CHECK(n == 4, "write full short write retry return");
		char buf[16];
		CHECK(read_file(fan_paths[0], buf, sizeof(buf)) == 4 && !strcmp(buf, "123\n"),
		      "write full short write retry content");
		close(fd);
	}
	{
		int fd = open(fan_paths[0], O_WRONLY | O_TRUNC);
		if (fd == -1) { fail("open"); return; }
		inject_write_mode = 2;
		ssize_t n = c_write_full(fd, "123\n", 4);
		inject_write_mode = 0;
		CHECK(n == -1, "write returning 0 must fail without looping");
		close(fd);
	}
}
