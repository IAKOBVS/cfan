#ifndef MACROS_H
#	define MACROS_H 1

#	include <stdio.h>
#	include <errno.h>
#	include <assert.h>

/**
 * @brief DBG: evaluate x only in DEBUG builds.
 * @param x Expression to evaluate when DEBUG is defined.
 * @note No-op otherwise; used for stderr tracing.
 * @anchor spec_DBG
 */
#	ifdef DEBUG
#		define DBG(x) (x)
#	else
#		define DBG(x)
#	endif

/**
 * @brief MAX: return the greater of two values.
 * @param x First value.
 * @param y Second value.
 * @note Evaluates operands more than once.
 * @anchor spec_MAX
 */
#	define MAX(x, y)    (((x) > (y)) ? (x) : (y))
/**
 * @brief MIN: return the lesser of two values.
 * @param x First value.
 * @param y Second value.
 * @note Evaluates operands more than once.
 * @anchor spec_MIN
 */
#	define MIN(x, y)    (((x) < (y)) ? (x) : (y))
/**
 * @brief LEN: number of elements in a fixed-size array.
 * @param X Array object (not a pointer).
 * @note Returns pointer-size ratio when applied to a pointer.
 * @anchor spec_LEN
 */
#	define LEN(X)       (sizeof(X) / sizeof(X[0]))
/**
 * @brief S_LITERAL: expand a string literal into pointer and length arguments.
 * @param s String literal.
 * @note Used with c_puts_len-style APIs.
 * @anchor spec_S_LITERAL
 */
#	define S_LITERAL(s) s, S_LEN(s)
/**
 * @brief S_LEN: length of a string literal without its NUL byte.
 * @param s String literal.
 * @note Compile-time constant; incorrect for non-literal pointers.
 * @anchor spec_S_LEN
 */
#	define S_LEN(s)     (sizeof(s) - 1)

/**
 * @brief ASSERT_FUNC: best available function name for diagnostics.
 * @note Uses __ASSERT_FUNCTION when provided by the C library.
 * @anchor spec_ASSERT_FUNC
 */
#	ifdef __ASSERT_FUNCTION
#		define ASSERT_FUNC __ASSERT_FUNCTION
#	else
#		define ASSERT_FUNC __func__
#	endif

/**
 * @brief CFAN_ASSERT: check a contract condition when asserts are enabled.
 * @param cond Scalar expression that must be true; must not have side effects.
 * @pre cond is side-effect free and evaluates to a scalar value.
 * @note Evaluates cond exactly once. Expands to ((void)0) and does not
 *   evaluate cond unless ENABLE_ASSERTS is defined; otherwise it evaluates
 *   cond via assert(cond). On failure it reports file:line:function and the
 *   failed expression to stderr and aborts.
 * @anchor spec_CFAN_ASSERT
 */
#	if defined(ENABLE_ASSERTS)
#		define CFAN_ASSERT(cond) assert(cond)
#	else
#		define CFAN_ASSERT(cond) ((void)0)
#	endif /* ENABLE_ASSERTS */

/**
 * @brief DIE: report errno/location, clean up, and terminate the process.
 * @param x Statement executed after c_exit (normally unreachable).
 * @pre Failure has been detected.
 * @return void Does not return.
 * @note Calls c_exit(EXIT_FAILURE) so lock files are cleaned up.
 * @anchor spec_DIE
 */
#	define DIE(x)                                                                  \
		do {                                                                    \
			if (errno)                                                      \
				perror("");                                             \
			fprintf(stderr, "%s:%d:%s\n", __FILE__, __LINE__, ASSERT_FUNC); \
			c_exit(EXIT_FAILURE);                                           \
			x;                                                              \
		} while (0)

/**
 * @brief DIE_GRACEFUL: report failure, clean up, and terminate the process.
 * @param x Statement executed after c_exit (normally unreachable).
 * @pre Failure has been detected.
 * @return void Does not return.
 * @note Same shutdown path as DIE; named separately at call sites for clarity.
 * @anchor spec_DIE_GRACEFUL
 */
#	define DIE_GRACEFUL(x)                                                         \
		do {                                                                    \
			if (errno)                                                      \
				perror("");                                             \
			fprintf(stderr, "%s:%d:%s\n", __FILE__, __LINE__, ASSERT_FUNC); \
			c_exit(EXIT_FAILURE);                                           \
			x;                                                              \
		} while (0)

/**
 * @brief HAS_BUILTIN: probe for a compiler builtin.
 * @param name Builtin name.
 * @note Expands to 0 when no probe mechanism exists.
 * @anchor spec_HAS_BUILTIN
 */
#	ifdef __glibc_has_builtin
#		define HAS_BUILTIN(name) __glibc_has_builtin(name)
#	elif defined __has_builtin
#		define HAS_BUILTIN(name) __has_builtin(name)
#	else
#		define HAS_BUILTIN(name) 0
#	endif /* has_builtin */

/**
 * @brief likely/unlikely: branch prediction hints.
 * @note Fall back to the plain expression when no builtin is available.
 * @anchor spec_likely_unlikely
 */
#	if defined __glibc_unlikely && defined __glibc_likely
#		define likely(x)   __glibc_likely(x)
#		define unlikely(x) __glibc_unlikely(x)
#	elif ((defined __GNUC__ && (__GNUC__ >= 3)) || defined __clang__) && HAS_BUILTIN(__builtin_expect)
#		define likely(x)   __builtin_expect((x), 1)
#		define unlikely(x) __builtin_expect((x), 0)
#	else
#		define likely(x)   (x)
#		define unlikely(x) (x)
#	endif /* unlikely */

/**
 * @brief HAVE_NANOSLEEP: whether POSIX nanosleep is declared.
 * @note Derived from _POSIX_C_SOURCE.
 * @anchor spec_HAVE_NANOSLEEP
 */
#	if defined _POSIX_C_SOURCE && _POSIX_C_SOURCE >= 199309L
#		define HAVE_NANOSLEEP 1
#	else
#		define HAVE_NANOSLEEP 0
#	endif /* Posix 199309L */

/**
 * @brief HAS_ATTRIBUTE: probe for a compiler attribute.
 * @param attr Attribute name.
 * @note Expands to 0 when no probe mechanism exists.
 * @anchor spec_HAS_ATTRIBUTE
 */
#	ifdef __glibc_has_attribute
#		define HAS_ATTRIBUTE(attr) __glibc_has_attribute(attr)
#	elif defined __has_attribute
#		define HAS_ATTRIBUTE(attr) __has_attribute(attr)
#	else
#		define HAS_ATTRIBUTE(attr) 0
#	endif /* has_attribute */

/**
 * @brief ATTR_INLINE_: portable C inline keyword selection.
 * @note Chooses __inline, C99 inline, or nothing.
 * @anchor spec_ATTR_INLINE_
 */
#	ifndef ATTR_INLINE_
#		ifdef __inline
#			define ATTR_INLINE_ __inline
#		elif (defined __cplusplus || (defined __STDC_VERSION__ && __STDC_VERSION__ >= 199901L))
#			define ATTR_INLINE_ inline
#		else
#			define ATTR_INLINE_
#		endif
#	endif

/**
 * @brief ATTR_INLINE: request inlining of small helpers.
 * @note Uses compiler attributes when available; otherwise plain inline.
 * @anchor spec_ATTR_INLINE
 */
#	ifdef __always_inline
#		define ATTR_INLINE __always_inline
#	elif HAS_ATTRIBUTE(__always_inline__)
#		define ATTR_INLINE __attribute__((__always_inline__)) ATTR_INLINE_
#	else
#		define ATTR_INLINE
#	endif

#endif /* MACROS_H */
