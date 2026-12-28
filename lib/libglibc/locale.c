/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

/*
 * Locales, character types and multibyte strings.  A locale_t is looked
 * into by <ctype.h>'s macros and by libstdc++, so it has glibc's shape.
 * A mbstate_t has 8 bytes there and 128 here: it holds the bytes of an
 * incomplete character, which is all that encodings without shift states
 * need.
 */

#include "glibc.h"

#include <ctype.h>
#include <iconv.h>
#include <langinfo.h>
#include <limits.h>
#include <locale.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <wchar.h>
#include <wctype.h>

/* The categories: 0 to 5, LC_ALL, and those that only glibc has. */
#define	L_LC_ALL	6
#define	L_NCAT		13

static const int cats[] = {
	LC_CTYPE, LC_NUMERIC, LC_TIME, LC_COLLATE, LC_MONETARY, LC_MESSAGES,
	LC_ALL,
};

struct llocale {
	void		*data[L_NCAT];
	const uint16_t	*b;
	const int32_t	*lower, *upper;
	const char	*names[L_NCAT];
	/* From here on it is ours. */
	locale_t	native;
	uint16_t	bs[384];
	int32_t		lowers[384], uppers[384];
};
__CTASSERT(offsetof(struct llocale, b) == 104);
__CTASSERT(offsetof(struct llocale, names) == 128);

#define	L_GLOBAL	((struct llocale *)-1)

static struct llocale global;
static _Thread_local struct llocale *current
    [[gnu::tls_model("initial-exec")]];
static _Thread_local locale_t before
    [[gnu::tls_model("initial-exec")]];

/* For the values from -128 to 255; those below -1 are chars with a sign. */
static void
tables(struct llocale *l)
{
	static int (*const is[])(int, locale_t) = {
		isupper_l, islower_l, isalpha_l, isdigit_l, isxdigit_l,
		isspace_l, isprint_l, isgraph_l, isblank_l, iscntrl_l,
		ispunct_l, isalnum_l,
	};
	uint16_t b;

	for (int i = 0; i < 384; i++) {
		const int v = i - 128, c = v < -1 ? v + 256 : v;

		if (c == -1) {
			l->bs[i] = 0;
			l->lowers[i] = l->uppers[i] = -1;
			continue;
		}
		b = 0;
		for (unsigned int j = 0; j < __arraycount(is); j++) {
			if (is[j](c, l->native))
				b |= (uint16_t)(j < 8 ? 0x100 << j :
				    1 << (j - 8));
		}
		l->bs[i] = b;
		l->lowers[i] = tolower_l(c, l->native);
		l->uppers[i] = toupper_l(c, l->native);
		/* The result is that of a char again. */
		if (v < -1) {
			l->lowers[i] = (signed char)l->lowers[i];
			l->uppers[i] = (signed char)l->uppers[i];
		}
	}
	l->b = l->bs + 128;
	l->lower = l->lowers + 128;
	l->upper = l->uppers + 128;
}

static void __attribute__((__constructor__))
init(void)
{

	global.native = LC_GLOBAL_LOCALE;
	for (size_t i = 0; i < L_NCAT; i++)
		global.names[i] = "C";
	tables(&global);
}

locale_t
gl_native_locale(struct llocale *l)
{

	return l == L_GLOBAL || l == NULL ? LC_GLOBAL_LOCALE : l->native;
}

static struct llocale *
cur(void)
{

	return current != NULL ? current : &global;
}

GLIBC(const uint16_t **, __ctype_b_loc, (void))
{

	return &cur()->b;
}

GLIBC(const int32_t **, __ctype_tolower_loc, (void))
{

	return &cur()->lower;
}

GLIBC(const int32_t **, __ctype_toupper_loc, (void))
{

	return &cur()->upper;
}

GLIBC(size_t, __ctype_get_mb_cur_max, (void))
{

	return MB_CUR_MAX;
}

GLIBC(char *, setlocale, (int cat, const char *name))
{
	char *r;

	if (cat < 0 || cat >= (int)__arraycount(cats)) {
		/* Paper sizes and the like: always "C". */
		return cat >= 0 && cat < L_NCAT && (name == NULL ||
		    *name == '\0' || strcmp(name, "C") == 0) ?
		    __UNCONST("C") : NULL;
	}
	r = E(setlocale(cats[cat], name));
	if (r != NULL && name != NULL)
		tables(&global);
	return r;
}

GLIBC(struct lconv *, localeconv, (void))
{

	/* The members after n_sign_posn have another order. */
	static struct lconv r;
	const struct lconv *l = localeconv();
	char *p;

	r = *l;
	p = &r.int_p_cs_precedes;
	p[0] = l->int_p_cs_precedes;
	p[1] = l->int_p_sep_by_space;
	p[2] = l->int_n_cs_precedes;
	p[3] = l->int_n_sep_by_space;
	p[4] = l->int_p_sign_posn;
	p[5] = l->int_n_sign_posn;
	return &r;
}

GLIBC(void, freelocale, (struct llocale *l))
{

	if (l == NULL || l == L_GLOBAL)
		return;
	freelocale(l->native);
	free(__UNCONST(l->names[0]));
	free(l);
}
GLIBC_ALIAS(__freelocale, freelocale);

GLIBC(struct llocale *, newlocale, (int mask, const char *name,
    struct llocale *base))
{
	locale_t nbase = 0, n;
	struct llocale *l;
	int m = 0;
	char *s;

	if (mask == 1 << L_LC_ALL)
		mask |= 0x3f;
	if ((mask & 0x3f) == 0x3f)
		m = LC_ALL_MASK;
	else for (int i = 0; i < L_LC_ALL; i++) {
		if (mask & (1 << i))
			m |= 1 << cats[i];
	}

	if ((l = calloc(1, sizeof(*l))) == NULL ||
	    (s = strdup(name)) == NULL) {
		free(l);
		gl_errno = LINUX_ENOMEM;
		return NULL;
	}
	if (base != NULL && base != L_GLOBAL)
		nbase = E(duplocale(base->native));
	if ((n = E(newlocale(m, name, nbase))) == 0) {
		if (nbase != 0)
			freelocale(nbase);
		free(s);
		free(l);
		return NULL;
	}
	l->native = n;
	for (size_t i = 0; i < L_NCAT; i++)
		l->names[i] = s;
	tables(l);
	gl_freelocale(base);
	return l;
}
GLIBC_ALIAS(__newlocale, newlocale);

GLIBC(struct llocale *, duplocale, (struct llocale *o))
{
	struct llocale *l;
	char *s;

	if (o == L_GLOBAL)
		o = &global;
	if ((l = calloc(1, sizeof(*l))) == NULL ||
	    (s = strdup(o->names[0])) == NULL) {
		free(l);
		gl_errno = LINUX_ENOMEM;
		return NULL;
	}
	if ((l->native = E(duplocale(o->native))) == 0) {
		free(s);
		free(l);
		return NULL;
	}
	for (size_t i = 0; i < L_NCAT; i++)
		l->names[i] = s;
	tables(l);
	return l;
}
GLIBC_ALIAS(__duplocale, duplocale);

GLIBC(struct llocale *, uselocale, (struct llocale *l))
{
	struct llocale *o = current != NULL ? current : L_GLOBAL;

	if (l == NULL || l == o)
		return o;
	if (l == L_GLOBAL) {
		/* Back to what the thread had, maybe one of the program's. */
		(void)uselocale(before);
		current = NULL;
	} else if (o == L_GLOBAL) {
		before = uselocale(l->native);
		current = l;
	} else {
		(void)uselocale(l->native);
		current = l;
	}
	return o;
}
GLIBC_ALIAS(__uselocale, uselocale);

/* The numbers have the category in the upper half. */
static const struct {
	int	l;
	nl_item	n;
} items[] = {
	{ 0x0000e, CODESET },
	{ 0x10000, RADIXCHAR },
	{ 0x10001, THOUSEP },
	{ 0x20026, AM_STR },
	{ 0x20027, PM_STR },
	{ 0x20028, D_T_FMT },
	{ 0x20029, D_FMT },
	{ 0x2002a, T_FMT },
	{ 0x2002b, T_FMT_AMPM },
	{ 0x2002c, ERA },
	{ 0x2002e, ERA_D_FMT },
	{ 0x2002f, ALT_DIGITS },
	{ 0x20030, ERA_D_T_FMT },
	{ 0x20031, ERA_T_FMT },
	{ 0x4000f, CRNCYSTR },
	{ 0x50000, YESEXPR },
	{ 0x50001, NOEXPR },
};

static char *
langinfo(int item, locale_t loc)
{
	const struct lconv *c;

	if (item == 14) {
		char *set = nl_langinfo_l(CODESET, loc);

		/* The other name of ASCII. */
		return strcmp(set, "646") == 0 ?
		    __UNCONST("ANSI_X3.4-1968") : set;
	}
	for (size_t i = 0; i < __arraycount(items); i++) {
		if (items[i].l == item)
			return nl_langinfo_l(items[i].n, loc);
	}
	if (item >= 0x20000 && item < 0x20007)
		return nl_langinfo_l(ABDAY_1 + item - 0x20000, loc);
	if (item >= 0x20007 && item < 0x2000e)
		return nl_langinfo_l(DAY_1 + item - 0x20007, loc);
	if (item >= 0x2000e && item < 0x2001a)
		return nl_langinfo_l(ABMON_1 + item - 0x2000e, loc);
	if (item >= 0x2001a && item < 0x20026)
		return nl_langinfo_l(MON_1 + item - 0x2001a, loc);

	/* These are only used by libstdc++. */
	c = localeconv_l(loc);
	switch (item) {
	case 0x10002:
		return c->grouping;
	case 0x10003:		/* wide characters, not pointers to them */
	case 0x10004: {
		const char *s = item == 0x10003 ? c->decimal_point :
		    c->thousands_sep;
		wchar_t wc = 0;

		(void)mbtowc_l(&wc, s, strlen(s), loc);
		return (char *)(uintptr_t)wc;
	}
	case 0x40000:
		return c->int_curr_symbol;
	case 0x40001:
		return c->currency_symbol;
	case 0x40002:
		return c->mon_decimal_point;
	case 0x40003:
		return c->mon_thousands_sep;
	case 0x40004:
		return c->mon_grouping;
	case 0x40005:
		return c->positive_sign;
	case 0x40006:
		return c->negative_sign;
	case 0x40007:
		return __UNCONST(&c->int_frac_digits);
	case 0x40008:
		return __UNCONST(&c->frac_digits);
	case 0x40009:
		return __UNCONST(&c->p_cs_precedes);
	case 0x4000a:
		return __UNCONST(&c->p_sep_by_space);
	case 0x4000b:
		return __UNCONST(&c->n_cs_precedes);
	case 0x4000c:
		return __UNCONST(&c->n_sep_by_space);
	case 0x4000d:
		return __UNCONST(&c->p_sign_posn);
	case 0x4000e:
		return __UNCONST(&c->n_sign_posn);
	}
	MISSING("nl_langinfo: item 0x%x", item);
	return __UNCONST("");
}

GLIBC(char *, nl_langinfo_l, (int item, struct llocale *l))
{

	return langinfo(item, gl_native_locale(l));
}
GLIBC_ALIAS(__nl_langinfo_l, nl_langinfo_l);

GLIBC(char *, nl_langinfo, (int item))
{
	const locale_t loc = uselocale(0);

	return langinfo(item, loc != 0 ? loc : LC_GLOBAL_LOCALE);
}

/* Functions with a locale; most have two names. */
#define	N	gl_native_locale
#define	LOCALE(type, name, args, call)					\
	GLIBC(type, name, args) { return E(call); }			\
	GLIBC_ALIAS(__##name, name);

LOCALE(int, strcoll_l, (const char *a, const char *b, struct llocale *l),
    strcoll_l(a, b, N(l)))
LOCALE(size_t, strxfrm_l, (char *d, const char *s, size_t n,
    struct llocale *l), strxfrm_l(d, s, n, N(l)))
LOCALE(int, wcscoll_l, (const wchar_t *a, const wchar_t *b,
    struct llocale *l), wcscoll_l(a, b, N(l)))
LOCALE(size_t, wcsxfrm_l, (wchar_t *d, const wchar_t *s, size_t n,
    struct llocale *l), wcsxfrm_l(d, s, n, N(l)))
LOCALE(size_t, strftime_l, (char *s, size_t n, const char *f,
    const struct tm *t, struct llocale *l), strftime_l(s, n, f, t, N(l)))
LOCALE(size_t, wcsftime_l, (wchar_t *s, size_t n, const wchar_t *f,
    const struct tm *t, struct llocale *l), wcsftime_l(s, n, f, t, N(l)))
LOCALE(double, strtod_l, (const char *s, char **e, struct llocale *l),
    strtod_l(s, e, N(l)))
LOCALE(float, strtof_l, (const char *s, char **e, struct llocale *l),
    strtof_l(s, e, N(l)))
LOCALE(long double, strtold_l, (const char *s, char **e, struct llocale *l),
    strtold_l(s, e, N(l)))
LOCALE(long, strtol_l, (const char *s, char **e, int b, struct llocale *l),
    strtol_l(s, e, b, N(l)))
LOCALE(unsigned long, strtoul_l, (const char *s, char **e, int b,
    struct llocale *l), strtoul_l(s, e, b, N(l)))
LOCALE(wctype_t, wctype_l, (const char *s, struct llocale *l),
    wctype_l(s, N(l)))
LOCALE(int, iswctype_l, (wint_t c, wctype_t t, struct llocale *l),
    iswctype_l(c, t, N(l)))
LOCALE(wint_t, towlower_l, (wint_t c, struct llocale *l),
    towlower_l(c, N(l)))
LOCALE(wint_t, towupper_l, (wint_t c, struct llocale *l),
    towupper_l(c, N(l)))
LOCALE(int, strcasecmp_l, (const char *a, const char *b, struct llocale *l),
    strcasecmp_l(a, b, N(l)))
LOCALE(int, strncasecmp_l, (const char *a, const char *b, size_t n,
    struct llocale *l), strncasecmp_l(a, b, n, N(l)))

/* Multibyte strings. */
typedef struct {
	int	n;		/* bytes in b */
	char	b[4];
} lmbstate_t;

GLIBC(size_t, mbrtowc, (wchar_t *wc, const char *s, size_t n, lmbstate_t *ps))
{
	static _Thread_local lmbstate_t own;
	char buf[sizeof(ps->b) + MB_LEN_MAX];
	size_t have, more, r;
	mbstate_t st;
	wchar_t w;

	if (ps == NULL)
		ps = &own;
	if (s == NULL) {
		wc = NULL;
		s = "";
		n = 1;
	}
	if (n == 0)
		return (size_t)-2;
	memset(&st, 0, sizeof(st));
	have = (size_t)ps->n;
	if (have == 0) {
		r = E(mbrtowc(&w, s, n, &st));
		if (r == (size_t)-2) {
			if (n > sizeof(ps->b)) {
				(void)FAIL(EILSEQ);
				return (size_t)-1;
			}
			memcpy(ps->b, s, n);
			ps->n = (int)n;
			return r;
		}
	} else {
		more = n < MB_LEN_MAX ? n : MB_LEN_MAX;
		memcpy(buf, ps->b, have);
		memcpy(buf + have, s, more);
		r = E(mbrtowc(&w, buf, have + more, &st));
		if (r == (size_t)-2) {
			if (have + more > sizeof(ps->b)) {
				(void)FAIL(EILSEQ);
				return (size_t)-1;
			}
			memcpy(ps->b + have, s, more);
			ps->n = (int)(have + more);
			return r;
		}
		if (r != 0 && r != (size_t)-1)
			r -= have;
	}
	if (r == (size_t)-1)
		return r;
	ps->n = 0;
	if (wc != NULL)
		*wc = w;
	return r;
}
GLIBC_ALIAS(__mbrtowc, mbrtowc);

GLIBC(size_t, mbrlen, (const char *s, size_t n, lmbstate_t *ps))
{
	static _Thread_local lmbstate_t own;

	return gl_mbrtowc(NULL, s, n, ps != NULL ? ps : &own);
}
GLIBC_ALIAS(__mbrlen, mbrlen);

GLIBC(int, mbsinit, (const lmbstate_t *ps))
{

	return ps == NULL || ps->n == 0;
}

GLIBC(size_t, wcrtomb, (char *s, wchar_t wc, lmbstate_t *ps))
{
	char buf[MB_LEN_MAX];
	mbstate_t st;

	memset(&st, 0, sizeof(st));
	if (ps != NULL)
		ps->n = 0;
	if (s == NULL)
		return E(wcrtomb(buf, L'\0', &st));
	return E(wcrtomb(s, wc, &st));
}

GLIBC(size_t, mbsnrtowcs, (wchar_t *d, const char **sp, size_t in, size_t n,
    lmbstate_t *ps))
{
	static _Thread_local lmbstate_t own;
	const char *s = *sp;
	size_t done = 0, r;
	lmbstate_t tmp;
	wchar_t w;

	if (ps == NULL)
		ps = &own;
	if (d == NULL) {
		tmp = *ps;
		ps = &tmp;
	}
	while ((d == NULL || done < n) && in > 0) {
		r = gl_mbrtowc(&w, s, in, ps);
		if (r == (size_t)-1) {
			if (d != NULL)
				*sp = s;
			return r;
		}
		if (r == (size_t)-2) {
			s += in;
			break;
		}
		if (d != NULL)
			d[done] = w;
		if (w == L'\0') {
			s = NULL;
			break;
		}
		s += r;
		in -= r;
		done++;
	}
	if (d != NULL)
		*sp = s;
	return done;
}

GLIBC(size_t, mbsrtowcs, (wchar_t *d, const char **sp, size_t n,
    lmbstate_t *ps))
{

	return gl_mbsnrtowcs(d, sp, SIZE_MAX / 2, n, ps);
}

GLIBC(size_t, wcsnrtombs, (char *d, const wchar_t **sp, size_t in, size_t n,
    lmbstate_t *ps))
{
	const wchar_t *s = *sp;
	char buf[MB_LEN_MAX];
	size_t done = 0, r;

	for (; in > 0; s++, in--) {
		r = gl_wcrtomb(buf, *s, NULL);
		if (r == (size_t)-1) {
			if (d != NULL)
				*sp = s;
			return r;
		}
		if (d != NULL) {
			if (done + r > n)
				break;
			memcpy(d + done, buf, r);
		}
		if (*s == L'\0') {
			done += r - 1;
			s = NULL;
			break;
		}
		done += r;
	}
	if (d != NULL)
		*sp = s;
	return done;
}

GLIBC(size_t, wcsrtombs, (char *d, const wchar_t **sp, size_t n,
    lmbstate_t *ps))
{

	return gl_wcsnrtombs(d, sp, SIZE_MAX / 2, n, ps);
}

GLIBC3(size_t, mbstowcs, wchar_t *, const char *, size_t)
GLIBC3(size_t, wcstombs, char *, const wchar_t *, size_t)
GLIBC3(int, mbtowc, wchar_t *, const char *, size_t)
GLIBC2(int, wctomb, char *, wchar_t)

/* iconv(3): the same, but for names, and errno. */
static const char *
charset(const char *name, char *buf, size_t len)
{
	size_t n;

	if (*name == '\0')
		return nl_langinfo(CODESET);
	n = strcspn(name, "/");
	if (n >= len)
		n = len - 1;
	memcpy(buf, name, n);
	buf[n] = '\0';
	if (strcasecmp(buf, "WCHAR_T") == 0 ||
	    strcasecmp(buf, "INTERNAL") == 0)
		return "UTF-32LE";
	return buf;
}

GLIBC(iconv_t, iconv_open, (const char *to, const char *from))
{
	char t[64], f[64];

	return E(iconv_open(charset(to, t, sizeof(t)),
	    charset(from, f, sizeof(f))));
}

GLIBC(size_t, iconv, (iconv_t cd, char **in, size_t *nin, char **out,
    size_t *nout))
{

	return E(iconv(cd, in, nin, out, nout));
}

GLIBC1(int, iconv_close, iconv_t)

/* gettext(3): there are no catalogs for such libraries. */
GLIBC(char *, gettext, (const char *id))
{

	return __UNCONST(id);
}

GLIBC(char *, dgettext, (const char *dom, const char *id))
{

	return __UNCONST(id);
}

GLIBC(char *, dcgettext, (const char *dom, const char *id, int cat))
{

	return __UNCONST(id);
}

GLIBC(char *, textdomain, (const char *dom))
{

	return __UNCONST(dom != NULL ? dom : "messages");
}

GLIBC(char *, bindtextdomain, (const char *dom, const char *dir))
{

	return __UNCONST(dir != NULL ? dir : "/usr/share/locale");
}

GLIBC(char *, bind_textdomain_codeset, (const char *dom, const char *set))
{

	return __UNCONST(set);
}

/* Conversions that set ERANGE. */
GLIBC2(double, strtod, const char *, char **)
GLIBC2(float, strtof, const char *, char **)
GLIBC2(long double, strtold, const char *, char **)
GLIBC3(long, strtol, const char *, char **, int)
GLIBC3(unsigned long, strtoul, const char *, char **, int)
GLIBC3(long long, strtoll, const char *, char **, int)
GLIBC3(unsigned long long, strtoull, const char *, char **, int)
GLIBC3(long, wcstol, const wchar_t *, wchar_t **, int)
GLIBC3(unsigned long, wcstoul, const wchar_t *, wchar_t **, int)
GLIBC3(long long, wcstoll, const wchar_t *, wchar_t **, int)
GLIBC3(unsigned long long, wcstoull, const wchar_t *, wchar_t **, int)
GLIBC2(double, wcstod, const wchar_t *, wchar_t **)
GLIBC2(float, wcstof, const wchar_t *, wchar_t **)
GLIBC_ALIAS(__isoc23_strtol, strtol);
GLIBC_ALIAS(__isoc23_strtoul, strtoul);
GLIBC_ALIAS(__isoc23_strtoll, strtoll);
GLIBC_ALIAS(__isoc23_strtoull, strtoull);
GLIBC_ALIAS(__isoc23_wcstol, wcstol);
GLIBC_ALIAS(__isoc23_wcstoul, wcstoul);
GLIBC_ALIAS(__isoc23_wcstoll, wcstoll);
GLIBC_ALIAS(__isoc23_wcstoull, wcstoull);
GLIBC_ALIAS(strtoimax, strtoll);
GLIBC_ALIAS(strtoumax, strtoull);
