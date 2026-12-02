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

/*
 * Formatting with Linux's printf extensions.
 *
 * Linux's vsnprintf takes a pointer conversion followed by letters as an
 * extension: %pV formats a nested struct va_format, %ps/%pS print a
 * symbol, %pe an error code's name, %pa/%pad a physical or DMA address,
 * %ph bytes in hex, %p4cc a four-character code.  NetBSD's printf
 * prints the pointer and then the letters.  linux_vsnprintf walks the
 * format itself, hands each ordinary conversion to NetBSD's snprintf,
 * and expands the extensions; printk and dev_printk format through it.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/errno.h>
#include <sys/ksyms.h>
#include <sys/stdarg.h>
#include <sys/systm.h>

#include <linux/printk.h>

struct lp_buf {
	char	*lb_buf;
	size_t	lb_size;
	size_t	lb_len;		/* what would have been written */
};

static void
lp_putn(struct lp_buf *b, const char *s, size_t n)
{

	if (b->lb_len < b->lb_size) {
		size_t room = b->lb_size - b->lb_len;

		memcpy(b->lb_buf + b->lb_len, s, MIN(n, room));
	}
	b->lb_len += n;
}

static void
lp_puts(struct lp_buf *b, const char *s)
{

	lp_putn(b, s, strlen(s));
}

static void __printflike(2, 3)
lp_printf(struct lp_buf *b, const char *fmt, ...)
{
	char tmp[128];
	va_list va;
	int n;

	va_start(va, fmt);
	n = vsnprintf(tmp, sizeof(tmp), fmt, va);
	va_end(va);
	if (n > 0)
		lp_putn(b, tmp, MIN((size_t)n, sizeof(tmp) - 1));
}

static void lp_format(struct lp_buf *, const char *, va_list *);

static const struct {
	int		err;
	const char	*name;
} lp_errnames[] = {
	{ EPERM, "EPERM" }, { ENOENT, "ENOENT" }, { EINTR, "EINTR" },
	{ EIO, "EIO" }, { ENXIO, "ENXIO" }, { E2BIG, "E2BIG" },
	{ EBADF, "EBADF" }, { EAGAIN, "EAGAIN" }, { ENOMEM, "ENOMEM" },
	{ EACCES, "EACCES" }, { EFAULT, "EFAULT" }, { EBUSY, "EBUSY" },
	{ EEXIST, "EEXIST" }, { ENODEV, "ENODEV" }, { EINVAL, "EINVAL" },
	{ ENOSPC, "ENOSPC" }, { ERANGE, "ERANGE" }, { EDEADLK, "EDEADLK" },
	{ ENOSYS, "ENOSYS" }, { ETIMEDOUT, "ETIMEDOUT" },
	{ EOPNOTSUPP, "EOPNOTSUPP" }, { ENOTTY, "ENOTTY" },
	{ EPROTO, "EPROTO" }, { ECANCELED, "ECANCELED" },
	{ EOVERFLOW, "EOVERFLOW" }, { ENOEXEC, "ENOEXEC" },
};

/* %pe: an error pointer's errno by name, else its number.  */
static void
lp_errname(struct lp_buf *b, const void *p)
{
	const intptr_t v = (intptr_t)p;
	size_t i;

	if (v < 0 && v >= -4095) {
		for (i = 0; i < __arraycount(lp_errnames); i++) {
			if (lp_errnames[i].err == -v) {
				lp_printf(b, "-%s", lp_errnames[i].name);
				return;
			}
		}
		lp_printf(b, "%jd", (intmax_t)v);
		return;
	}
	lp_printf(b, "%p", p);
}

/* %ps, %pS: the symbol at addr, with the offset for %pS.  */
static void
lp_symbol(struct lp_buf *b, const void *addr, bool offset)
{
	const char *mod, *sym;
	unsigned long val;

	if (ksyms_getname(&mod, &sym, (vaddr_t)addr,
		KSYMS_CLOSEST|KSYMS_PROC) != 0) {
		lp_printf(b, "%p", addr);
		return;
	}
	lp_puts(b, sym);
	if (offset && ksyms_getval(mod, sym, &val, KSYMS_ANY) == 0 &&
	    (vaddr_t)addr != val)
		lp_printf(b, "+0x%lx", (unsigned long)((vaddr_t)addr - val));
}

/* %ph[CDN]: width bytes in hex, separated by ' ', ':', '-' or nothing.  */
static void
lp_hex(struct lp_buf *b, const unsigned char *p, int width, char sep)
{
	int i;

	if (width < 0)
		width = 1;
	for (i = 0; i < MIN(width, 64); i++) {
		if (i > 0 && sep != '\0')
			lp_putn(b, &sep, 1);
		lp_printf(b, "%02x", p[i]);
	}
}

/*
 * The %p conversion at *fmtp (just after the 'p'), with its extension
 * letters, if any; advances *fmtp past them.
 */
static void
lp_pointer(struct lp_buf *b, const char **fmtp, const void *p, int width)
{
	const char *f = *fmtp;

	switch (*f) {
	case 'V': {
		const struct va_format *vaf = p;
		va_list va;

		f++;
		va_copy(va, *vaf->va);
		lp_format(b, vaf->fmt, &va);
		va_end(va);
		break;
	}
	case 's': case 'f':
		f++;
		lp_symbol(b, p, false);
		break;
	case 'S': case 'F': case 'B':
		f++;
		if (*f == 'R' || *f == 'b')
			f++;
		lp_symbol(b, p, true);
		break;
	case 'e':
		f++;
		lp_errname(b, p);
		break;
	case 'a':
		f++;
		if (*f == 'd') {
			f++;
			lp_printf(b, "0x%016jx",
			    (uintmax_t)*(const uint64_t *)p);
		} else {
			if (*f == 'p')
				f++;
			lp_printf(b, "0x%016jx",
			    (uintmax_t)*(const uint64_t *)p);
		}
		break;
	case 'h': {
		char sep = ' ';

		f++;
		switch (*f) {
		case 'C': sep = ':'; f++; break;
		case 'D': sep = '-'; f++; break;
		case 'N': sep = '\0'; f++; break;
		}
		lp_hex(b, p, width, sep);
		break;
	}
	case '4':
		if (f[1] == 'c' && f[2] == 'c') {
			const uint32_t v = *(const uint32_t *)p;
			char c[5];
			int i;

			f += 3;
			for (i = 0; i < 4; i++) {
				const char ch = (v >> (8 * i)) & 0x7f;

				c[i] = (ch >= 0x20 && ch < 0x7f) ? ch : '.';
			}
			c[4] = '\0';
			lp_printf(b, "%s %s-endian (0x%08x)", c,
			    (v & (1U << 31)) ? "big" : "little", v);
			break;
		}
		/* FALLTHROUGH */
	default:
		/* Plain %p, or an extension not handled: the pointer.  */
		while ((*f >= 'a' && *f <= 'z') || (*f >= 'A' && *f <= 'Z') ||
		    (*f >= '0' && *f <= '9'))
			f++;
		lp_printf(b, "%p", p);
		break;
	}
	*fmtp = f;
}

static void
lp_format(struct lp_buf *b, const char *fmt, va_list *ap)
{
	const char *f = fmt, *spec;
	char sfmt[32];
	int width, prec, lmod;

	while (*f != '\0') {
		const char *pct = strchr(f, '%');

		if (pct == NULL) {
			lp_puts(b, f);
			return;
		}
		lp_putn(b, f, pct - f);
		f = spec = pct + 1;
		if (*f == '%') {
			lp_putn(b, "%", 1);
			f++;
			continue;
		}

		/* Flags, width, precision, length.  */
		while (*f != '\0' && strchr("-+ #0'", *f) != NULL)
			f++;
		width = -1;
		if (*f == '*') {
			width = va_arg(*ap, int);
			f++;
		} else if (*f >= '0' && *f <= '9') {
			width = 0;
			while (*f >= '0' && *f <= '9')
				width = 10 * width + (*f++ - '0');
		}
		prec = -1;
		if (*f == '.') {
			f++;
			prec = 0;
			if (*f == '*') {
				prec = va_arg(*ap, int);
				f++;
			} else {
				while (*f >= '0' && *f <= '9')
					prec = 10 * prec + (*f++ - '0');
			}
		}
		lmod = 0;		/* 1 h, 2 hh, 3 l, 4 ll, 5 z, 6 t, 7 j */
		switch (*f) {
		case 'h':
			lmod = (f[1] == 'h') ? 2 : 1;
			f += lmod;
			break;
		case 'l':
			lmod = (f[1] == 'l') ? 4 : 3;
			f += lmod - 2;
			break;
		case 'q':
			lmod = 4;
			f++;
			break;
		case 'z':
			lmod = 5;
			f++;
			break;
		case 't':
			lmod = 6;
			f++;
			break;
		case 'j':
			lmod = 7;
			f++;
			break;
		}
		if (*f == '\0')
			return;

		/* The conversion spec, with each '*' replaced by its value.  */
		{
			size_t n = 0;
			const char *s;
			bool dot = false;

			sfmt[n++] = '%';
			for (s = spec; s < f && n < sizeof(sfmt) - 16; s++) {
				if (*s == '.')
					dot = true;
				if (*s == '*') {
					n += snprintf(sfmt + n, sizeof(sfmt) - n,
					    "%d", dot ? prec : width);
					continue;
				}
				sfmt[n++] = *s;
			}
			sfmt[n++] = *f;
			sfmt[n] = '\0';
		}

		switch (*f++) {
		case 'd': case 'i':
			switch (lmod) {
			case 3: lp_printf(b, sfmt, va_arg(*ap, long)); break;
			case 4: lp_printf(b, sfmt, va_arg(*ap, long long));
				break;
			case 5: lp_printf(b, sfmt, va_arg(*ap, ssize_t)); break;
			case 6: lp_printf(b, sfmt, va_arg(*ap, ptrdiff_t));
				break;
			case 7: lp_printf(b, sfmt, va_arg(*ap, intmax_t));
				break;
			default: lp_printf(b, sfmt, va_arg(*ap, int)); break;
			}
			break;
		case 'u': case 'o': case 'x': case 'X':
			switch (lmod) {
			case 3: lp_printf(b, sfmt, va_arg(*ap, unsigned long));
				break;
			case 4: lp_printf(b, sfmt,
				    va_arg(*ap, unsigned long long));
				break;
			case 5: lp_printf(b, sfmt, va_arg(*ap, size_t)); break;
			case 6: lp_printf(b, sfmt, va_arg(*ap, ptrdiff_t));
				break;
			case 7: lp_printf(b, sfmt, va_arg(*ap, uintmax_t));
				break;
			default: lp_printf(b, sfmt, va_arg(*ap, unsigned));
				break;
			}
			break;
		case 'c':
			lp_printf(b, sfmt, va_arg(*ap, int));
			break;
		case 's': {
			const char *s = va_arg(*ap, const char *);

			lp_printf(b, sfmt, s != NULL ? s : "(null)");
			break;
		}
		case 'p':
			lp_pointer(b, &f, va_arg(*ap, const void *), width);
			break;
		default:
			/* Unknown: print the spec itself, as Linux does.  */
			lp_puts(b, sfmt);
			break;
		}
	}
}

int
linux_vsnprintf(char *buf, size_t size, const char *fmt, va_list ap)
{
	struct lp_buf b = { .lb_buf = buf, .lb_size = size, .lb_len = 0 };
	va_list va;

	va_copy(va, ap);
	lp_format(&b, fmt, &va);
	va_end(va);
	if (size > 0)
		buf[MIN(b.lb_len, size - 1)] = '\0';
	return (int)MIN(b.lb_len, (size_t)INT_MAX);
}

int
linux_snprintf(char *buf, size_t size, const char *fmt, ...)
{
	va_list va;
	int n;

	va_start(va, fmt);
	n = linux_vsnprintf(buf, size, fmt, va);
	va_end(va);
	return n;
}

int
linux_vprintk(const char *fmt, va_list ap)
{
	char buf[512];
	int n;

	n = linux_vsnprintf(buf, sizeof(buf), fmt, ap);
	printf("%s", buf);
	return n;
}

int
linux_printk(const char *fmt, ...)
{
	va_list va;
	int n;

	va_start(va, fmt);
	n = linux_vprintk(fmt, va);
	va_end(va);
	return n;
}
