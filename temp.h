#ifndef TEMP_H
#define TEMP_H 1

#include "macros.h"
#include "util.h"
#include <unistd.h>

static unsigned int
c_temp_fd_get(int fd)
{
	char buf[S_LEN("100") + S_LEN("000") + S_LEN("\n")];
	ssize_t read_sz = c_read_line_at(fd, buf, sizeof(buf), 0);
	if (unlikely(read_sz == -1))
		return (unsigned int)-1;
	/* Need at least one digit before the three millidegree zeros. */
	if (unlikely(read_sz <= (ssize_t)S_LEN("000")))
		return (unsigned int)-1;
	read_sz -= (ssize_t)S_LEN("000");
	buf[read_sz] = '\0';
	return c_atou_le3(buf, (int)read_sz);
}

#endif /* TEMP_H */

