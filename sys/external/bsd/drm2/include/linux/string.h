/*	$NetBSD: string.h,v 1.11 2021/12/19 11:45:01 riastradh Exp $	*/

/*-
 * Copyright (c) 2013 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Taylor R. Campbell.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef _LINUX_STRING_H_
#define _LINUX_STRING_H_

#include <sys/types.h>
#include <sys/cdefs.h>
#include <sys/errno.h>
#include <sys/null.h>
#include <sys/systm.h>

#include <linux/compiler.h>
#include <linux/err.h>
#include <linux/slab.h>

static inline void *
memchr_inv(const void *buffer, int c, size_t len)
{
	const uint8_t byte = c;	/* XXX lose */
	const char *p;

	for (p = buffer; len-- > 0; p++)
		if (*p != byte)
			return __UNCONST(p);

	return NULL;
}

static inline void *
kmemdup(const void *src, size_t len, gfp_t gfp)
{
	void *dst;

	dst = kmalloc(len, gfp);
	if (dst == NULL)
		return NULL;

	(void)memcpy(dst, src, len);
	return dst;
}

static inline char *
kstrndup(const char *src, size_t maxlen, gfp_t gfp)
{
	char *dst;
	size_t len;

	if (src == NULL)
		return NULL;

	len = strnlen(src, maxlen);
	dst = kmalloc(len + 1, gfp);
	if (dst == NULL)
		return NULL;

	(void)memcpy(dst, src, len);
	dst[len] = '\0';

	return dst;
}

static inline char *
kstrdup(const char *src, gfp_t gfp)
{

	if (src == NULL)
		return NULL;
	return kstrndup(src, strlen(src), gfp);
}

static inline ssize_t
__strscpy(char *dst, const char *src, size_t dstsize)
{
	size_t n = dstsize;

	/* If no space for a NUL terminator, fail.  */
	if (n == 0)
		return -E2BIG;

	/* Copy until we get a NUL terminator or the end of the buffer.  */
	while ((*dst++ = *src++) != '\0') {
		if (__predict_false(--n == 0)) {
			dst[-1] = '\0'; /* NUL-terminate */
			return -E2BIG;
		}
	}

	/* Return the number of bytes copied, excluding NUL.  */
	return dstsize - n;
}

/* strscpy, then zero the rest of DST so no stale bytes leak out.  */
static inline ssize_t
__strscpy_pad(char *dst, const char *src, size_t dstsize)
{
	ssize_t ret = __strscpy(dst, src, dstsize);
	size_t len = (ret < 0) ? (dstsize ? dstsize - 1 : 0) : (size_t)ret;

	if (dstsize > len + 1)
		memset(dst + len + 1, 0, dstsize - len - 1);
	return ret;
}

/*
 * strscpy(dst, src[, size]): without a size (Linux 6.8+), dst must be
 * an array and its size is used.
 */
#define	__strscpy_array(dst, src)					      \
	__strscpy((dst), (src), sizeof(dst) + __must_be_array(dst))
#define	__strscpy_sel(_1, _2, _3, NAME, ...)	NAME
#define	strscpy(...)							      \
	__strscpy_sel(__VA_ARGS__, __strscpy, __strscpy_array, x)(__VA_ARGS__)
#define	__strscpy_pad_array(dst, src)					      \
	__strscpy_pad((dst), (src), sizeof(dst) + __must_be_array(dst))
#define	strscpy_pad(...)						      \
	__strscpy_sel(__VA_ARGS__, __strscpy_pad, __strscpy_pad_array,	      \
	    x)(__VA_ARGS__)

/* The first c in the first count bytes of s, or NULL.  */
static inline char *
strnchr(const char *s, size_t count, int c)
{

	for (; count-- && *s != '\0'; s++) {
		if (*s == (char)c)
			return __UNCONST(s);
	}
	return NULL;
}

/*
 * memdup_user(ubuf, len), memdup_user_nul(ubuf, len): a kmalloc'd copy
 * of len bytes from user space, the second NUL-terminated; an
 * ERR_PTR on failure.
 */
static inline void *
memdup_user(const void *ubuf, size_t len)
{
	void *buf;
	int error;

	buf = kmalloc(len, GFP_KERNEL);
	if (buf == NULL)
		return ERR_PTR(-ENOMEM);
	if ((error = copyin(ubuf, buf, len)) != 0) {
		kfree(buf);
		return ERR_PTR(-error);
	}
	return buf;
}

static inline char *
memdup_user_nul(const void *ubuf, size_t len)
{
	char *buf;
	int error;

	if (len == SIZE_MAX)
		return ERR_PTR(-ENOMEM);
	buf = kmalloc(len + 1, GFP_KERNEL);
	if (buf == NULL)
		return ERR_PTR(-ENOMEM);
	if ((error = copyin(ubuf, buf, len)) != 0) {
		kfree(buf);
		return ERR_PTR(-error);
	}
	buf[len] = '\0';
	return buf;
}

/*
 * strndup_user(ustr, n): a kmalloc'd copy of the NUL-terminated string
 * ustr from user space, n bytes at most with the NUL; -EINVAL if it is
 * longer, else an ERR_PTR on failure.
 */
static inline char *
strndup_user(const char *ustr, long n)
{
	char *buf;
	size_t done;
	int error;

	if (n <= 0)
		return ERR_PTR(-EINVAL);
	buf = kmalloc(n, GFP_KERNEL);
	if (buf == NULL)
		return ERR_PTR(-ENOMEM);
	if ((error = copyinstr(ustr, buf, n, &done)) != 0) {
		kfree(buf);
		return ERR_PTR(error == ENAMETOOLONG ? -EINVAL : -error);
	}
	return buf;
}

/* An array of n elements of size bytes: overflow is -EOVERFLOW.  */
static inline void *
memdup_array_user(const void *ubuf, size_t n, size_t size)
{

	if (size != 0 && n > SIZE_MAX / size)
		return ERR_PTR(-EOVERFLOW);
	return memdup_user(ubuf, n * size);
}

/*
 * Copies from user space for kvfree, in kvmalloc memory, as Linux's:
 * beyond a page it is vmalloc memory, which callers that hand it to a
 * device walk page by page (virtio-gpu's command buffers).
 */
void	*vmemdup_user(const void *, size_t);

static inline void *
vmemdup_array_user(const void *ubuf, size_t n, size_t size)
{

	if (size != 0 && n > SIZE_MAX / size)
		return ERR_PTR(-EOVERFLOW);
	return vmemdup_user(ubuf, n * size);
}

static inline void *
memset32(uint32_t *buf, uint32_t v, size_t n)
{
	uint32_t *p = buf;

	while (n --> 0)
		*p++ = v;

	return buf;
}

static inline void *
memset64(uint64_t *buf, uint64_t v, size_t n)
{
	uint64_t *p = buf;

	while (n --> 0)
		*p++ = v;

	return buf;
}

static inline void *
memset_p(void **buf, void *v, size_t n)
{
	void **p = buf;

	while (n --> 0)
		*p++ = v;

	return buf;
}

/*
 * str_has_prefix(str, prefix)
 *
 *	If STR starts with PREFIX, return the length of PREFIX; otherwise
 *	return 0.  (The previous macro returned strncmp's result, which is
 *	0 exactly when STR *does* start with PREFIX -- inverted.)
 */
static inline size_t
str_has_prefix(const char *str, const char *prefix)
{
	size_t len = strlen(prefix);

	return strncmp(str, prefix, len) == 0 ? len : 0;
}

static inline int
match_string(const char *const *haystack, size_t n, const char *needle)
{
	int i;

	for (i = 0; i < n; i++) {
		if (haystack[i] == NULL)
			break;
		if (strcmp(haystack[i], needle) == 0)
			return i;
		if (i == INT_MAX)
			break;
	}
	return -EINVAL;
}

/* True if the n bytes at s are all zero.  */
static inline bool
mem_is_zero(const void *s, size_t n)
{
	const unsigned char *p = s;

	while (n--) {
		if (*p++ != 0)
			return false;
	}
	return true;
}

/*
 * Copy string src into the char array dest (not NUL-terminated), padding
 * the rest with pad (strtomem_pad) or leaving it (strtomem).  dest must
 * be an array: its size is taken with sizeof.
 */
#define	strtomem_pad(dest, src, pad)	do {				      \
	const size_t __stm_size = sizeof(dest);				      \
	const char *__stm_src = (src);					      \
	const size_t __stm_len = strnlen(__stm_src, __stm_size);	      \
	memcpy((dest), __stm_src, __stm_len);				      \
	memset((char *)(dest) + __stm_len, (pad), __stm_size - __stm_len);    \
} while (0)

#define	strtomem(dest, src)	do {					      \
	const size_t __stm_size = sizeof(dest);				      \
	const char *__stm_src = (src);					      \
	memcpy((dest), __stm_src, strnlen(__stm_src, __stm_size));	      \
} while (0)

/* First occurrence of needle in the first len bytes of haystack.  */
static inline char *
strnstr(const char *haystack, const char *needle, size_t len)
{
	size_t n = strlen(needle);

	if (n == 0)
		return __UNCONST(haystack);
	for (; len >= n && *haystack != '\0'; haystack++, len--) {
		if (memcmp(haystack, needle, n) == 0)
			return __UNCONST(haystack);
	}
	return NULL;
}

/* str past its leading white space.  */
static inline char *
skip_spaces(const char *str)
{
	while (*str == ' ' || (*str >= '\t' && *str <= '\r'))
		str++;
	return __UNCONST(str);
}

/* s without white space at either end: the end is cut off in place.  */
static inline char *
strim(char *s)
{
	size_t size = strlen(s);
	char *end;

	if (size == 0)
		return s;
	end = s + size - 1;
	while (end >= s && isspace((unsigned char)*end))
		end--;
	end[1] = '\0';
	return skip_spaces(s);
}

/* The first c in s, or s's terminating NUL.  */
static inline char *
strchrnul(const char *s, int c)
{
	while (*s != '\0' && *s != (char)c)
		s++;
	return __UNCONST(s);
}

/* A copy of count elements of element_size bytes; NULL on overflow.  */
static inline void *
kmemdup_array(const void *src, size_t count, size_t element_size, gfp_t gfp)
{
	size_t size;

	if (__builtin_mul_overflow(count, element_size, &size))
		return NULL;
	return kmemdup(src, size, gfp);
}

#endif  /* _LINUX_STRING_H_ */
