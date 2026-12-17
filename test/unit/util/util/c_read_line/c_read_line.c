/* spec_c_read_line */
static void
contract_c_read_line(void)
{
	{
		FILE *f = tmpfile();
		if (!f) { fail("tmpfile"); return; }
		fwrite("55000\n", 1, 6, f); fflush(f); rewind(f);
		char buf[16];
		ssize_t n = c_read_line(fileno(f), buf, sizeof(buf));
		fclose(f);
		if (n != 5 || strcmp(buf, "55000") != 0) fail("read line basic");
	}
	{
		FILE *f = tmpfile();
		if (!f) { fail("tmpfile"); return; }
		fwrite("55000", 1, 5, f); fflush(f); rewind(f);
		char buf[16];
		ssize_t n = c_read_line(fileno(f), buf, sizeof(buf));
		fclose(f);
		if (n != 5 || strcmp(buf, "55000") != 0) fail("read line no newline");
	}
	{
		FILE *f = tmpfile();
		if (!f) { fail("tmpfile"); return; }
		char buf[16] = "x";
		ssize_t n = c_read_line(fileno(f), buf, sizeof(buf));
		fclose(f);
		if (n != 0 || buf[0] != '\0') fail("read line empty");
	}
	{
		char buf[16];
		if (c_read_line(-1, buf, sizeof(buf)) != -1) fail("read line bad fd");
	}
	{
		int sv[2];
		if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == -1) { fail("socketpair"); return; }
		pid_t pid = fork();
		if (pid == -1) { fail("fork"); close(sv[0]); close(sv[1]); return; }
		if (pid == 0) {
			close(sv[0]);
			const struct timespec ts = {0, 20000000L};
			(void)write(sv[1], "55", 2);
			nanosleep(&ts, NULL);
			(void)write(sv[1], "000\n", 4);
			close(sv[1]);
			_exit(0);
		}
		close(sv[1]);
		const struct timespec ts = {0, 5000000L};
		nanosleep(&ts, NULL);
		char buf[16];
		ssize_t n = c_read_line(sv[0], buf, sizeof(buf));
		close(sv[0]);
		int status;
		(void)waitpid(pid, &status, 0);
		if (n != 5 || strcmp(buf, "55000") != 0) fail("read line partial");
	}
	{
		int fd = open(temp_paths[0], O_RDONLY);
		if (fd == -1) { fail("open"); return; }
		char buf[8] = "x";
		CHECK(c_read_line(fd, buf, 0) == -1, "read line cap 0");
		CHECK(buf[0] == 'x', "read line cap 0 must not write");
		close(fd);
	}
	{
		int fd = open(temp_paths[0], O_RDONLY);
		if (fd == -1) { fail("open"); return; }
		char buf[8];
		CHECK(c_read_line(fd, buf, 1) == 0 && buf[0] == '\0', "read line cap 1");
		close(fd);
	}
	{
		int fd = open(temp_paths[0], O_RDONLY);
		if (fd == -1) { fail("open"); return; }
		char buf[4];
		CHECK(c_read_line(fd, buf, sizeof(buf)) == 3 && !strcmp(buf, "550"),
		      "line truncated to cap-1");
		close(fd);
	}
	{
		int fd = open(temp_paths[0], O_WRONLY);
		if (fd == -1) { fail("open"); return; }
		char buf[8];
		CHECK(c_read_line(fd, buf, sizeof(buf)) == -1, "unreadable fd -> -1");
		close(fd);
	}
	{
		int fd = open(temp_paths[0], O_RDONLY);
		if (fd == -1) { fail("open"); return; }
		char buf[16];
		inject_read_eintr = 1;
		ssize_t n = c_read_line(fd, buf, sizeof(buf));
		inject_read_eintr = 0;
		CHECK(n == 5 && !strcmp(buf, "55000"), "read line EINTR retry");
		close(fd);
	}
}
