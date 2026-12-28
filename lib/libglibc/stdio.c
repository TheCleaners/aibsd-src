/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

/*
 * <stdio.h> and <wchar.h>'s part of it.  To a library a FILE is ours, and
 * it only ever has a pointer.  Formats differ in %m, which has to be the
 * other errno, and in glibc's old names for a few modifiers.
 */

#include "glibc.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wchar.h>

FILE *gl_stdin = stdin;
FILE *gl_stdout = stdout;
FILE *gl_stderr = stderr;
GLIBC_NAME(stdin);
GLIBC_NAME(stdout);
GLIBC_NAME(stderr);

/* A conversion's flags, width, precision and length. */
#define	BETWEEN	"-+ #0123456789.*'$hljztLq"

/*
 * The format to use in place of fmt.  *mem is to be freed afterwards, and
 * most often NULL.
 */
const char *
gl_format(const char *fmt, char **mem)
{
	const char *p, *q, *err;
	size_t len, m = 0;
	char *n;

	*mem = NULL;
	for (p = fmt; (p = strchr(p, '%')) != NULL; p = q + 1) {
		q = p + 1 + strspn(p + 1, BETWEEN);
		if (*q == '\0')
			break;
		if (*q == 'm' || *q == 'Z')
			m++;
	}
	if (m == 0)
		return fmt;

	err = strerror(gl_to_errno(gl_errno));
	len = strlen(fmt) + m * (2 * strlen(err) + 1) + 1;
	if ((n = *mem = malloc(len)) == NULL)
		return fmt;
	for (p = fmt; *p != '\0'; p = q) {
		if (*p != '%') {
			q = p + 1;
			*n++ = *p;
			continue;
		}
		q = p + 1 + strspn(p + 1, BETWEEN);
		if (*q == 'm') {
			for (const char *e = err; *e != '\0'; e++) {
				if (*e == '%')
					*n++ = '%';
				*n++ = *e;
			}
			q++;
			continue;
		}
		memcpy(n, p, (size_t)(q - p));
		n += q - p;
		if (*q == 'Z') {
			*n++ = 'z';
			q++;
		}
		/* What follows is copied, a second '%' of "%%" included. */
		if (*q != '\0')
			*n++ = *q++;
	}
	*n = '\0';
	return *mem;
}

#define	PRINT(call) do {						\
	char *mem;							\
	fmt = gl_format(fmt, &mem);					\
	r = E(call);							\
	free(mem);							\
} while (0)

#define	VARIADIC(name, last, ...) ({					\
	va_list ap;							\
	va_start(ap, last);						\
	int ret_ = gl_##name(__VA_ARGS__, ap);				\
	va_end(ap);							\
	ret_;								\
})

GLIBC(int, vfprintf, (FILE *fp, const char *fmt, va_list ap))
{
	int r;

	PRINT(vfprintf(fp, fmt, ap));
	return r;
}

GLIBC(int, vsnprintf, (char *s, size_t n, const char *fmt, va_list ap))
{
	int r;

	PRINT(vsnprintf(s, n, fmt, ap));
	return r;
}

GLIBC(int, vsprintf, (char *s, const char *fmt, va_list ap))
{
	int r;

	PRINT(vsprintf(s, fmt, ap));
	return r;
}

GLIBC(int, vasprintf, (char **s, const char *fmt, va_list ap))
{
	int r;

	PRINT(vasprintf(s, fmt, ap));
	return r;
}

GLIBC(int, vdprintf, (int fd, const char *fmt, va_list ap))
{
	int r;

	PRINT(vdprintf(fd, fmt, ap));
	return r;
}

GLIBC(int, vprintf, (const char *fmt, va_list ap))
{

	return gl_vfprintf(gl_stdout, fmt, ap);
}

GLIBC(int, printf, (const char *fmt, ...))
{

	return VARIADIC(vfprintf, fmt, gl_stdout, fmt);
}

GLIBC(int, fprintf, (FILE *fp, const char *fmt, ...))
{

	return VARIADIC(vfprintf, fmt, fp, fmt);
}

GLIBC(int, sprintf, (char *s, const char *fmt, ...))
{

	return VARIADIC(vsprintf, fmt, s, fmt);
}

GLIBC(int, snprintf, (char *s, size_t n, const char *fmt, ...))
{

	return VARIADIC(vsnprintf, fmt, s, n, fmt);
}

GLIBC(int, asprintf, (char **s, const char *fmt, ...))
{

	return VARIADIC(vasprintf, fmt, s, fmt);
}

GLIBC(int, dprintf, (int fd, const char *fmt, ...))
{

	return VARIADIC(vdprintf, fmt, fd, fmt);
}

/* What -D_FORTIFY_SOURCE makes of them. */
static void
check(size_t have, size_t want)
{

	if (want > have)
		gl_die("buffer overflow detected");
}

GLIBC(int, __vfprintf_chk, (FILE *fp, int flag, const char *fmt, va_list ap))
{

	return gl_vfprintf(fp, fmt, ap);
}

GLIBC(int, __vprintf_chk, (int flag, const char *fmt, va_list ap))
{

	return gl_vfprintf(gl_stdout, fmt, ap);
}

GLIBC(int, __fprintf_chk, (FILE *fp, int flag, const char *fmt, ...))
{

	return VARIADIC(vfprintf, fmt, fp, fmt);
}

GLIBC(int, __printf_chk, (int flag, const char *fmt, ...))
{

	return VARIADIC(vfprintf, fmt, gl_stdout, fmt);
}

GLIBC(int, __vsnprintf_chk, (char *s, size_t n, int flag, size_t size,
    const char *fmt, va_list ap))
{

	check(size, n);
	return gl_vsnprintf(s, n, fmt, ap);
}

GLIBC(int, __snprintf_chk, (char *s, size_t n, int flag, size_t size,
    const char *fmt, ...))
{

	check(size, n);
	return VARIADIC(vsnprintf, fmt, s, n, fmt);
}

GLIBC(int, __vsprintf_chk, (char *s, int flag, size_t size, const char *fmt,
    va_list ap))
{
	int r;

	r = gl_vsnprintf(s, size, fmt, ap);
	if (r >= 0)
		check(size, (size_t)r + 1);
	return r;
}

GLIBC(int, __sprintf_chk, (char *s, int flag, size_t size, const char *fmt,
    ...))
{

	return VARIADIC(__vsprintf_chk, fmt, s, flag, size, fmt);
}

GLIBC(int, __vasprintf_chk, (char **s, int flag, const char *fmt, va_list ap))
{

	return gl_vasprintf(s, fmt, ap);
}

GLIBC(int, __asprintf_chk, (char **s, int flag, const char *fmt, ...))
{

	return VARIADIC(vasprintf, fmt, s, fmt);
}

GLIBC(char *, __fgets_chk, (char *s, size_t size, int n, FILE *fp))
{

	if (n > 0)
		check(size, (size_t)n);
	return E(fgets(s, n, fp));
}

GLIBC(size_t, __fread_chk, (void *p, size_t len, size_t size, size_t n,
    FILE *fp))
{

	if (size != 0 && n > len / size)
		check(0, 1);
	return E(fread(p, size, n, fp));
}

/* Wide output has no %m that anybody uses. */
GLIBC4(int, vswprintf, wchar_t *, size_t, const wchar_t *, va_list)
GLIBC3(int, vfwprintf, FILE *, const wchar_t *, va_list)

GLIBC(int, swprintf, (wchar_t *s, size_t n, const wchar_t *fmt, ...))
{

	return VARIADIC(vswprintf, fmt, s, n, fmt);
}

GLIBC(int, __swprintf_chk, (wchar_t *s, size_t n, int flag, size_t size,
    const wchar_t *fmt, ...))
{

	check(size, n);
	return VARIADIC(vswprintf, fmt, s, n, fmt);
}

GLIBC(int, fwprintf, (FILE *fp, const wchar_t *fmt, ...))
{

	return VARIADIC(vfwprintf, fmt, fp, fmt);
}

/*
 * The scanf() of programs that don't ask for C99 takes "%as" for "allocate
 * the string", which has become "%ms".
 */
static const char *
scan_format(const char *fmt, char **mem)
{
	char *p;

	*mem = NULL;
	if (strstr(fmt, "a[") == NULL && strstr(fmt, "as") == NULL &&
	    strstr(fmt, "aS") == NULL)
		return fmt;
	if ((*mem = strdup(fmt)) == NULL)
		return fmt;
	for (p = *mem; (p = strchr(p, '%')) != NULL; p++) {
		p += 1 + strspn(p + 1, "*0123456789$");
		if (*p == '\0')
			break;
		if (*p == 'a' && (p[1] == 's' || p[1] == 'S' || p[1] == '['))
			*p = 'm';
	}
	return *mem;
}

GLIBC(int, vsscanf, (const char *s, const char *fmt, va_list ap))
{
	char *mem;
	int r;

	fmt = scan_format(fmt, &mem);
	r = E(vsscanf(s, fmt, ap));
	free(mem);
	return r;
}

GLIBC(int, vfscanf, (FILE *fp, const char *fmt, va_list ap))
{
	char *mem;
	int r;

	fmt = scan_format(fmt, &mem);
	r = E(vfscanf(fp, fmt, ap));
	free(mem);
	return r;
}

GLIBC(int, sscanf, (const char *s, const char *fmt, ...))
{

	return VARIADIC(vsscanf, fmt, s, fmt);
}

GLIBC(int, fscanf, (FILE *fp, const char *fmt, ...))
{

	return VARIADIC(vfscanf, fmt, fp, fmt);
}

GLIBC(int, __isoc99_vsscanf, (const char *s, const char *fmt, va_list ap))
{

	return E(vsscanf(s, fmt, ap));
}

GLIBC(int, __isoc99_vfscanf, (FILE *fp, const char *fmt, va_list ap))
{

	return E(vfscanf(fp, fmt, ap));
}

GLIBC(int, __isoc99_sscanf, (const char *s, const char *fmt, ...))
{

	return VARIADIC(__isoc99_vsscanf, fmt, s, fmt);
}

GLIBC(int, __isoc99_fscanf, (FILE *fp, const char *fmt, ...))
{

	return VARIADIC(__isoc99_vfscanf, fmt, fp, fmt);
}
GLIBC_ALIAS(__isoc23_vsscanf, __isoc99_vsscanf);
GLIBC_ALIAS(__isoc23_vfscanf, __isoc99_vfscanf);
GLIBC_ALIAS(__isoc23_sscanf, __isoc99_sscanf);
GLIBC_ALIAS(__isoc23_fscanf, __isoc99_fscanf);

/* glibc has more letters in the mode: "m", "c" and ",ccs=NAME". */
static const char *
mode(const char *s, char *buf, size_t len)
{
	size_t n = 0;

	for (; *s != '\0' && *s != ',' && n + 1 < len; s++) {
		if (*s != 'm' && *s != 'c')
			buf[n++] = *s;
	}
	buf[n] = '\0';
	return buf;
}

GLIBC(FILE *, fopen, (const char *path, const char *m))
{
	char buf[8];

	return E(fopen(path, mode(m, buf, sizeof(buf))));
}
GLIBC_ALIAS(fopen64, fopen);

GLIBC(FILE *, fdopen, (int fd, const char *m))
{
	char buf[8];

	return E(fdopen(fd, mode(m, buf, sizeof(buf))));
}

GLIBC(FILE *, freopen, (const char *path, const char *m, FILE *fp))
{
	char buf[8];

	return E(freopen(path, mode(m, buf, sizeof(buf)), fp));
}
GLIBC_ALIAS(freopen64, freopen);

GLIBC1(int, fclose, FILE *)
GLIBC1(int, fflush, FILE *)
GLIBC1(int, fileno, FILE *)
GLIBC4(size_t, fread, void *, size_t, size_t, FILE *)
GLIBC4(size_t, fwrite, const void *, size_t, size_t, FILE *)
GLIBC2(int, fputs, const char *, FILE *)
GLIBC1(int, puts, const char *)
GLIBC3(char *, fgets, char *, int, FILE *)
GLIBC3(int, fseek, FILE *, long, int)
GLIBC3(int, fseeko, FILE *, off_t, int)
GLIBC_ALIAS(fseeko64, fseeko);
GLIBC1(long, ftell, FILE *)
GLIBC1(off_t, ftello, FILE *)
GLIBC_ALIAS(ftello64, ftello);
GLIBC2(int, ungetc, int, FILE *)
GLIBC4(int, setvbuf, FILE *, char *, int, size_t)
GLIBC2(FILE *, popen, const char *, const char *)
GLIBC2(int, rename, const char *, const char *)
GLIBC1(int, remove, const char *)
GLIBC3(ssize_t, getline, char **, size_t *, FILE *)
GLIBC4(ssize_t, getdelim, char **, size_t *, int, FILE *)
GLIBC_ALIAS(__getdelim, getdelim);
GLIBC3(FILE *, fmemopen, void *, size_t, const char *)
GLIBC2(FILE *, open_memstream, char **, size_t *)
GLIBC1(wint_t, fgetwc, FILE *)
GLIBC_ALIAS(getwc, fgetwc);
GLIBC2(wint_t, fputwc, wchar_t, FILE *)
GLIBC_ALIAS(putwc, fputwc);
GLIBC2(wint_t, ungetwc, wint_t, FILE *)

GLIBC(FILE *, tmpfile, (void))
{

	return E(tmpfile());
}
GLIBC_ALIAS(tmpfile64, tmpfile);

GLIBC(int, pclose, (FILE *fp))
{
	const int r = E(pclose(fp));

	return r == -1 ? -1 : gl_from_status(r);
}

GLIBC(int, fgetc, (FILE *fp))
{

	return E(fgetc(fp));
}
GLIBC_ALIAS(getc, fgetc);
GLIBC_ALIAS(_IO_getc, fgetc);

GLIBC(int, fputc, (int c, FILE *fp))
{

	return E(fputc(c, fp));
}
GLIBC_ALIAS(putc, fputc);
GLIBC_ALIAS(_IO_putc, fputc);

GLIBC(int, putchar, (int c))
{

	return E(fputc(c, stdout));
}

GLIBC(int, getchar, (void))
{

	return E(fgetc(stdin));
}

/* struct mntent is the same, but we only read the table. */
struct lmntent {
	char	*mnt_fsname, *mnt_dir, *mnt_type, *mnt_opts;
	int	mnt_freq, mnt_passno;
};

GLIBC(FILE *, setmntent, (const char *path, const char *m))
{

	return gl_fopen(path, m);
}

GLIBC(int, endmntent, (FILE *fp))
{

	if (fp != NULL)
		(void)fclose(fp);
	return 1;
}

/* Undo the octal escapes for white space. */
static char *
field(char **p)
{
	char *s, *r, *w;
	int n;

	while ((s = strsep(p, " \t\n")) != NULL && *s == '\0')
		continue;
	if (s == NULL)
		return NULL;
	for (r = w = s; *r != '\0'; w++) {
		if (r[0] == '\\' && r[1] >= '0' && r[1] <= '3' &&
		    r[2] != '\0' && r[3] != '\0') {
			n = (r[1] - '0') * 64 + (r[2] - '0') * 8 + r[3] - '0';
			*w = (char)n;
			r += 4;
		} else
			*w = *r++;
	}
	*w = '\0';
	return s;
}

GLIBC(struct lmntent *, getmntent_r, (FILE *fp, struct lmntent *m, char *buf,
    int len))
{
	char *p, *s;

	while (fgets(buf, len, fp) != NULL) {
		p = buf;
		if ((m->mnt_fsname = field(&p)) == NULL ||
		    m->mnt_fsname[0] == '#')
			continue;
		if ((m->mnt_dir = field(&p)) == NULL ||
		    (m->mnt_type = field(&p)) == NULL)
			continue;
		if ((m->mnt_opts = field(&p)) == NULL)
			m->mnt_opts = m->mnt_type + strlen(m->mnt_type);
		m->mnt_freq = (s = field(&p)) != NULL ? atoi(s) : 0;
		m->mnt_passno = (s = field(&p)) != NULL ? atoi(s) : 0;
		return m;
	}
	return NULL;
}

GLIBC(struct lmntent *, getmntent, (FILE *fp))
{
	static struct lmntent m;
	static char buf[4096];

	return gl_getmntent_r(fp, &m, buf, sizeof(buf));
}

GLIBC(char *, hasmntopt, (const struct lmntent *m, const char *opt))
{
	const size_t n = strlen(opt);
	char *p = m->mnt_opts;

	for (; (p = strstr(p, opt)) != NULL; p += n) {
		if ((p == m->mnt_opts || p[-1] == ',') &&
		    (p[n] == '\0' || p[n] == ',' || p[n] == '='))
			return p;
	}
	return NULL;
}

/* A position is the offset only: there is no state that depends on it. */
struct lfpos {
	int64_t		off;
	uint64_t	state;
};

GLIBC(int, fgetpos, (FILE *fp, struct lfpos *pos))
{
	const off_t off = E(ftello(fp));

	if (off == -1)
		return -1;
	pos->off = off;
	pos->state = 0;
	return 0;
}
GLIBC_ALIAS(fgetpos64, fgetpos);

GLIBC(int, fsetpos, (FILE *fp, const struct lfpos *pos))
{

	return E(fseeko(fp, pos->off, SEEK_SET));
}
GLIBC_ALIAS(fsetpos64, fsetpos);
