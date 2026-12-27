/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#ifndef	_LINUX_SEQ_BUF_H_
#define	_LINUX_SEQ_BUF_H_

#include <sys/types.h>
#include <sys/stdarg.h>
#include <sys/systm.h>

/*
 * A fixed-size text buffer appended to with printf; overflow is
 * remembered rather than an error at each call.
 */
struct seq_buf {
	char	*buffer;
	size_t	size;
	size_t	len;		/* may exceed size-1 after overflow */
};

#define	DECLARE_SEQ_BUF(NAME, SIZE)					      \
	char __seq_buf_##NAME[SIZE];					      \
	struct seq_buf NAME = {						      \
		.buffer = (__seq_buf_##NAME[0] = '\0', __seq_buf_##NAME),     \
		.size = (SIZE),						      \
		.len = 0,						      \
	}

static inline void
seq_buf_init(struct seq_buf *s, char *buf, size_t size)
{
	s->buffer = buf;
	s->size = size;
	s->len = 0;
	if (size)
		buf[0] = '\0';
}

static inline bool
seq_buf_has_overflowed(const struct seq_buf *s)
{
	return s->len >= s->size;
}

static inline int __printflike(2, 3)
seq_buf_printf(struct seq_buf *s, const char *fmt, ...)
{
	va_list va;
	size_t avail = (s->len < s->size) ? s->size - s->len : 0;
	int n;

	va_start(va, fmt);
	n = vsnprintf(s->buffer + (avail ? s->len : 0), avail, fmt, va);
	va_end(va);
	if (n < 0)
		return -1;
	s->len += (size_t)n;
	return seq_buf_has_overflowed(s) ? -1 : 0;
}

/* The NUL-terminated contents (truncated if overflowed).  */
static inline const char *
seq_buf_str(struct seq_buf *s)
{
	if (s->size == 0)
		return "";
	if (s->len >= s->size)
		s->buffer[s->size - 1] = '\0';
	return s->buffer;
}

static inline void
seq_buf_clear(struct seq_buf *s)
{
	s->len = 0;
	if (s->size)
		s->buffer[0] = '\0';
}

static inline int
seq_buf_puts(struct seq_buf *s, const char *str)
{
	return seq_buf_printf(s, "%s", str);
}

#endif	/* _LINUX_SEQ_BUF_H_ */
