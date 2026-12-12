/*	$NetBSD$	*/

/*
 * Tests of kvprintf(9), run in a rump kernel (t_kvprintf).  Each test
 * returns NULL, or the place where it failed.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kmem.h>

#include "kernspace.h"

#define	STR1(x)	#x
#define	STR(x)	STR1(x)
#define	CHECK(expr)							      \
	do {								      \
		if (!(expr))						      \
			return __FILE__ ":" STR(__LINE__) ": " #expr;	      \
	} while (0)

#define	OUTSIZE	8192

struct out {
	char	*buf;
	size_t	len;		/* characters handed over */
	u_int	magic;
	u_int	badarg;		/* calls with a wrong argument or character */
};

#define	OUT_MAGIC	0x6b767066

static void
out_putc(int c, void *arg)
{
	struct out *o = arg;

	if (o->magic != OUT_MAGIC) {
		o->badarg++;
		return;
	}
	/* A character, not a sign-extended char. */
	if (c < 0 || c > 255)
		o->badarg++;
	if (o->len < OUTSIZE - 1)
		o->buf[o->len] = (char)c;
	o->len++;
}

static int __printflike(2, 3)
out_printf(struct out *o, const char *fmt, ...)
{
	va_list ap;
	int n;

	o->len = 0;
	memset(o->buf, 0, OUTSIZE);
	va_start(ap, fmt);
	n = kvprintf(fmt, out_putc, o, 10, ap);
	va_end(ap);
	return n;
}

static struct out *
out_create(void)
{
	struct out *o;

	o = kmem_zalloc(sizeof(*o), KM_SLEEP);
	o->buf = kmem_zalloc(OUTSIZE, KM_SLEEP);
	o->magic = OUT_MAGIC;
	return o;
}

static void
out_destroy(struct out *o)
{

	kmem_free(o->buf, OUTSIZE);
	kmem_free(o, sizeof(*o));
}

/*
 * The function gets what snprintf() writes, character for character,
 * and kvprintf() returns what snprintf() returns.
 */
#define	SAME(o, ref, ...)						      \
	do {								      \
		int n1_ = snprintf((ref), OUTSIZE, __VA_ARGS__);	      \
		int n2_ = out_printf((o), __VA_ARGS__);			      \
		CHECK(n1_ == n2_);					      \
		CHECK((o)->len == (size_t)n1_);				      \
		CHECK(strcmp((ref), (o)->buf) == 0);			      \
		CHECK((o)->badarg == 0);				      \
	} while (0)

static const char *
test_same(void)
{
	struct out *o = out_create();
	char *ref = kmem_alloc(OUTSIZE, KM_SLEEP);
	int here;

	SAME(o, ref, "plain text");
	SAME(o, ref, "%s", "");
	SAME(o, ref, "%d %i %u", -17, 42, 4000000000U);
	SAME(o, ref, "%x %X %#x %o %#o", 0xbeef, 0xbeef, 0xbeef, 0755, 0755);
	SAME(o, ref, "%ld %lu %lx", -5L, 5UL, 0xdeadbeefUL);
	SAME(o, ref, "%lld %llu %jd %ju %zu %td", -6LL, 6ULL, (intmax_t)-7,
	    (uintmax_t)7, (size_t)8, (ptrdiff_t)-9);
	SAME(o, ref, "%hd %hhu", (short)-3, (unsigned char)200);
	SAME(o, ref, "[%5d] [%-5d] [%05d] [%+d] [% d]", 12, 12, 12, 12, 12);
	SAME(o, ref, "[%10s] [%-10s] [%.3s] [%10.3s]", "abc", "abc",
	    "abcdef", "abcdef");
	SAME(o, ref, "[%*d] [%-*d] [%.*s]", 6, 1, 6, 1, 2, "xyz");
	SAME(o, ref, "%c%c%c 100%%", 'a', 'b', 'c');
	SAME(o, ref, "%p", &here);
	SAME(o, ref, "%s and %s", "one", "two");
	SAME(o, ref, "%#lx %08lx", 0UL, 0x1234UL);

	kmem_free(ref, OUTSIZE);
	out_destroy(o);
	return NULL;
}

/* Every character goes to the function, once, with the argument. */
static const char *
test_count(void)
{
	struct out *o = out_create();
	int i, n;

	n = out_printf(o, "%s", "");
	CHECK(n == 0 && o->len == 0);

	n = out_printf(o, "x");
	CHECK(n == 1 && o->len == 1 && o->buf[0] == 'x');

	n = out_printf(o, "%d", 12345);
	CHECK(n == 5 && o->len == 5);
	CHECK(strcmp(o->buf, "12345") == 0);

	/* Characters above 127 arrive as themselves. */
	n = out_printf(o, "%c", 0xe9);
	CHECK(n == 1 && o->len == 1);
	CHECK((unsigned char)o->buf[0] == 0xe9);
	CHECK(o->badarg == 0);

	for (i = 0; i < 100; i++)
		CHECK(out_printf(o, "%d:%s", i, "abc") == (i < 10 ? 5 : 6));
	out_destroy(o);
	return NULL;
}

/* More than any buffer inside the formatter holds. */
static const char *
test_long(void)
{
	struct out *o = out_create();
	char *big;
	size_t i;
	int n;

	n = out_printf(o, "%3000d|", 7);
	CHECK(n == 3001 && o->len == 3001);
	for (i = 0; i < 2999; i++)
		CHECK(o->buf[i] == ' ');
	CHECK(o->buf[2999] == '7' && o->buf[3000] == '|');

	n = out_printf(o, "%-3000d|", 7);
	CHECK(n == 3001 && o->buf[0] == '7' && o->buf[1] == ' ' &&
	    o->buf[3000] == '|');

	big = kmem_alloc(5001, KM_SLEEP);
	for (i = 0; i < 5000; i++)
		big[i] = (char)('a' + i % 26);
	big[5000] = '\0';
	n = out_printf(o, "<%s>", big);
	CHECK(n == 5002 && o->len == 5002);
	CHECK(o->buf[0] == '<' && o->buf[5001] == '>');
	CHECK(memcmp(o->buf + 1, big, 5000) == 0);

	/* The function is told of every character, also past what it keeps. */
	n = out_printf(o, "%s%s", big, big);
	CHECK(n == 10000 && o->len == 10000);

	kmem_free(big, 5001);
	out_destroy(o);
	return NULL;
}

static const struct {
	const char	*name;
	const char	*(*fn)(void);
} kvprintf_tests[] = {
	{ "same",	test_same },
	{ "count",	test_count },
	{ "long",	test_long },
};

void
rumptest_kvprintf(const char *name)
{
	const char *msg = "no such test";
	size_t i;

	for (i = 0; i < __arraycount(kvprintf_tests); i++) {
		if (strcmp(kvprintf_tests[i].name, name) == 0)
			msg = kvprintf_tests[i].fn();
	}
	if (msg != NULL)
		panic("kvprintf test %s: %s", name, msg);
}
