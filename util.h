#ifndef UTIL_H
#define UTIL_H 1

#include "macros.h"
#include <errno.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

/* Read one line into buf (cap includes room for the NUL terminator).
 * Retries EINTR and short reads, strips a trailing newline and always
 * NUL-terminates. Returns the content length, or -1 on error. */
static ATTR_INLINE ssize_t
c_read_line(int fd, char *buf, size_t cap)
{
	size_t total = 0;
	if (unlikely(fd < 0 || cap == 0))
		return -1;
	while (total < cap - 1) {
		ssize_t n = read(fd, buf + total, cap - 1 - total);
		if (unlikely(n == -1)) {
			if (errno != EINTR)
				return -1;
			continue;
		}
		if (unlikely(n == 0))
			break;
		char *nl = memchr(buf + total, '\n', (size_t)n);
		total += (size_t)n;
		if (nl != NULL) {
			total = (size_t)(nl - buf);
			break;
		}
	}
	buf[total] = '\0';
	return (ssize_t)total;
}

/* pread variant of c_read_line. The offset is advanced for each chunk so a
 * persistent fd can be re-read from the same starting offset each call. */
static ATTR_INLINE ssize_t
c_read_line_at(int fd, char *buf, size_t cap, off_t off)
{
	size_t total = 0;
	if (unlikely(fd < 0 || cap == 0))
		return -1;
	while (total < cap - 1) {
		ssize_t n = pread(fd, buf + total, cap - 1 - total,
		                  off + (off_t)total);
		if (unlikely(n == -1)) {
			if (errno != EINTR)
				return -1;
			continue;
		}
		if (unlikely(n == 0))
			break;
		char *nl = memchr(buf + total, '\n', (size_t)n);
		total += (size_t)n;
		if (nl != NULL) {
			total = (size_t)(nl - buf);
			break;
		}
	}
	buf[total] = '\0';
	return (ssize_t)total;
}

/* Write all len bytes, retrying EINTR and short writes. Returns len or -1. */
static ATTR_INLINE ssize_t
c_write_full(int fd, const void *buf, size_t len)
{
	const char *p = buf;
	size_t total = 0;
	if (unlikely(fd < 0 || len == 0))
		return fd < 0 ? -1 : 0;
	while (total < len) {
		ssize_t n = write(fd, p + total, len - total);
		if (unlikely(n == -1)) {
			if (errno != EINTR)
				return -1;
			continue;
		}
		if (unlikely(n == 0))
			return -1;
		total += (size_t)n;
	}
	return (ssize_t)total;
}

/* pwrite variant of c_write_full. */
static ATTR_INLINE ssize_t
c_pwrite_full(int fd, const void *buf, size_t len, off_t off)
{
	const char *p = buf;
	size_t total = 0;
	if (unlikely(fd < 0 || len == 0))
		return fd < 0 ? -1 : 0;
	while (total < len) {
		ssize_t n = pwrite(fd, p + total, len - total,
		                   off + (off_t)total);
		if (unlikely(n == -1)) {
			if (errno != EINTR)
				return -1;
			continue;
		}
		if (unlikely(n == 0))
			return -1;
		total += (size_t)n;
	}
	return (ssize_t)total;
}

static ATTR_INLINE unsigned int
c_atou_le3(const char *buf, int len)
{
	if (len == 2)
		return (unsigned int)((*(buf + 0) - '0') * 10
		                      + (*(buf + 1) - '0'));
	if (len == 3)
		return (unsigned int)((*(buf + 0) - '0') * 100
		                      + (*(buf + 1) - '0') * 10
		                      + (*(buf + 2) - '0'));
	return (unsigned int)(*(buf + 0) - '0');
}

/* Not nul-terminated */
static ATTR_INLINE char *
c_utoa_le3_p(unsigned int num, char *buf)
{
	if (likely((unsigned int)(num - 10) < 90)) {
		*(buf + 0) = (num / 10) + '0';
		*(buf + 1) = (num % 10) + '0';
		return buf + 2;
	}
	if (num > 99) {
		*(buf + 0) = (num / 100) + '0';
		*(buf + 1) = ((num / 10) % 10) + '0';
		*(buf + 2) = (num % 10) + '0';
		return buf + 3;
	}
	*(buf + 0) = num + '0';
	return buf + 1;
}

#endif /* UTIL_H */
