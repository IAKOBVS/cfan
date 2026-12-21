#ifndef TEMP_H
#define TEMP_H 1

#include "macros.h"
#include "util.h"
#include <unistd.h>

/**
 * @brief c_temp_fd_get: read a sysfs millidegree temperature from an open fd.
 *
 * Reads line at offset 0, strips trailing "000" millidegrees, NUL-terminates,
 * and parses with c_atou_le3.
 *
 * @pre fd refers to readable sysfs temp file containing millidegrees.
 * @param int fd Open file descriptor.
 *
 * @return unsigned int Temperature in degrees C, or (unsigned int)-1 on read/format failure.
 * @post File offset unchanged by pread semantics; returns parsed Celsius value.
 * @par Side Effects:
 *   Reads from file descriptor.
 * @par Threading and Reentrancy:
 *   Reentrant; no shared mutable state.
 *
 * @note Requires at least one digit before the trailing "000".
 * @anchor spec_c_temp_fd_get
 */
static unsigned int
c_temp_fd_get(int fd)
{
	/* -1 is tolerated: c_read_line_at reports it as a read failure. */
	CFAN_ASSERT(fd >= -1);
	char buf[S_LEN("100") + S_LEN("000") + S_LEN("\n")];
	ssize_t read_sz = c_read_line_at(fd, buf, sizeof(buf), 0);
	if (unlikely(read_sz == -1))
		return (unsigned int)-1;
	CFAN_ASSERT(read_sz <= (ssize_t)sizeof(buf) - 1);
	/* Need at least one digit before the three millidegree zeros. */
	if (unlikely(read_sz <= (ssize_t)S_LEN("000")))
		return (unsigned int)-1;
	read_sz -= (ssize_t)S_LEN("000");
	CFAN_ASSERT(read_sz >= 1);
	CFAN_ASSERT((size_t)read_sz < sizeof(buf));
	buf[read_sz] = '\0';
	return c_atou_le3(buf, (int)read_sz);
}

#endif /* TEMP_H */

