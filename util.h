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
/**
 * @brief c_read_line: read bytes from fd until newline, EOF, or buffer capacity.
 *
 * Reads one byte at a time into buf, omits '\n' from output, and returns count.
 *
 * @pre buf has capacity cap > 0; fd is readable.
 * @param int fd File descriptor to read.
 * @param char *buf Destination buffer.
 * @param size_t cap Buffer capacity.
 *
 * @return ssize_t Number of bytes stored, 0 on EOF before data, -1 on read error.
 * @post On success, buf contains line bytes without trailing newline.
 * @par Side Effects:
 *   Reads from fd; advances file offset.
 * @par Threading and Reentrancy:
 *   Reentrant; no shared mutable state.
 *
 * @note Partial lines larger than cap return cap bytes read so far.
 * @anchor spec_c_read_line
 */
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
/**
 * @brief c_read_line_at: read a line from fd at a fixed offset using pread.
 *
 * Like c_read_line but uses pread and does not modify fd offset.
 *
 * @pre buf has cap > 0; fd supports pread.
 * @param int fd File descriptor.
 * @param char *buf Destination buffer.
 * @param size_t cap Buffer capacity.
 * @param off_t off File offset to read from.
 *
 * @return ssize_t Bytes stored, 0 on EOF/no data, -1 on error.
 * @post fd offset is unchanged; buf contains bytes without trailing newline.
 * @par Side Effects:
 *   Reads from fd via pread.
 * @par Threading and Reentrancy:
 *   Reentrant; suitable for concurrent readers on same fd.
 *
 * @note Used for sysfs temperature reads.
 * @anchor spec_c_read_line_at
 */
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
/**
 * @brief c_write_full: write an entire buffer to fd, handling partial writes.
 *
 * Loops on write() until all len bytes are written or an error occurs.
 *
 * @pre fd is writable; buf points to len readable bytes unless len==0.
 * @param int fd File descriptor.
 * @param const void *buf Data buffer.
 * @param size_t len Bytes to write.
 *
 * @return ssize_t len on success, -1 on write error or zero-length write result.
 * @post On success, all bytes written; on failure, partial write may have occurred.
 * @par Side Effects:
 *   Writes to fd and advances file offset.
 * @par Threading and Reentrancy:
 *   Reentrant; callers must serialize shared fd if needed.
 *
 * @note Treats write() returning 0 as error to avoid infinite loops.
 * @anchor spec_c_write_full
 */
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
/**
 * @brief c_pwrite_full: write an entire buffer at offset using pwrite.
 *
 * Loops until len bytes are written at advancing offsets without changing fd offset.
 *
 * @pre fd supports pwrite; buf readable for len bytes.
 * @param int fd File descriptor.
 * @param const void *buf Data buffer.
 * @param size_t len Bytes to write.
 * @param off_t off Starting file offset.
 *
 * @return ssize_t len on success, -1 on error.
 * @post On success, len bytes written starting at off.
 * @par Side Effects:
 *   Writes to fd via pwrite.
 * @par Threading and Reentrancy:
 *   Reentrant; safe for offset-based concurrent writes to distinct regions.
 *
 * @note Used for sysfs attribute updates requiring offset 0.
 * @anchor spec_c_pwrite_full
 */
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

/**
 * @brief c_atou_le3: parse an unsigned decimal integer of length 1..3.
 *
 * Converts ASCII digits in buf[0..len-1] to unsigned int.
 *
 * @pre buf contains decimal digits; len is 1, 2, or 3.
 * @param const char *buf Digit buffer.
 * @param int len Number of digits to parse.
 *
 * @return unsigned int Parsed unsigned value.
 * @post No input mutation; returns numeric value of digits.
 * @par Side Effects:
 *   None.
 * @par Threading and Reentrancy:
 *   Pure/reentrant.
 *
 * @note Caller must ensure length and digit validity.
 * @anchor spec_c_atou_le3
 */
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
/**
 * @brief c_utoa_le3_p: format unsigned integer <=999 as decimal ASCII.
 *
 * Writes 1-3 digits into buf and returns pointer past last digit; no NUL added.
 *
 * @pre buf has at least 3 writable bytes; num <= 999 expected.
 * @param unsigned int num Value to format.
 * @param char *buf Output buffer.
 *
 * @return char * Pointer one past last written digit.
 * @post buf contains decimal representation of num.
 * @par Side Effects:
 *   Writes to caller buffer.
 * @par Threading and Reentrancy:
 *   Reentrant.
 *
 * @note Used by temp/fan formatting paths.
 * @anchor spec_c_utoa_le3_p
 */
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
