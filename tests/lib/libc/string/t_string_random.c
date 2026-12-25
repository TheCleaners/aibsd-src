/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * The string functions against byte-at-a-time models, with random
 * lengths, alignments and contents.  Many versions read whole words or
 * vectors, so the strings are placed at the very end or start of mapped
 * memory: reading into another page faults.  Copies must leave the bytes
 * around the destination alone.
 */

#include <sys/param.h>
#include <sys/mman.h>

#include <atf-c.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

/* ATF_REQUIRE_EQ as an expression */
#define	ATF_REQUIRE_EQ_FN(a, b)	same((a) == (b), #a)

#define	ROUNDS	50000
#define	SPACE	(npages * pagesize)

static size_t npages = 4;
static size_t pagesize;
static uint64_t seed;

static uint32_t
rnd(uint32_t n)
{

	seed ^= seed << 13;
	seed ^= seed >> 7;
	seed ^= seed << 17;
	return (uint32_t)((seed * 2685821657736338717ULL) >> 33) % n;
}

static void
same(bool ok, const char *what)
{

	ATF_REQUIRE_MSG(ok, "%s: wrong return value", what);
}

static int
sign(int x)
{

	return (x > 0) - (x < 0);
}

/* Some pages between two that cannot be touched. */
static char *
region(void)
{
	char *p = mmap(NULL, SPACE + 2 * pagesize, PROT_READ | PROT_WRITE,
	    MAP_PRIVATE | MAP_ANON, -1, 0);

	ATF_REQUIRE(p != MAP_FAILED);
	ATF_REQUIRE(mprotect(p, pagesize, PROT_NONE) == 0);
	ATF_REQUIRE(mprotect(p + pagesize + SPACE, pagesize,
	    PROT_NONE) == 0);
	return p + pagesize;
}

/* A place for n bytes in it: at its end, near its start, or across pages. */
static char *
place(char *space, size_t n)
{

	switch (rnd(3)) {
	case 0:
		return space + SPACE - n;
	case 1:
		return space + rnd(64);
	default:
		return space + SPACE / 2 - rnd((uint32_t)n + 1);
	}
}

/* A random string of n characters, few or many of them different. */
static char *
string(char *space, size_t n, uint32_t range)
{
	char *s = place(space, n + 1);

	for (size_t i = 0; i < n; i++)
		s[i] = rnd(16) ? (char)(1 + rnd(range)) :
		    (char)(128 + rnd(128));
	s[n] = '\0';
	return s;
}

static size_t
length(void)
{

	return rnd(4) ? rnd(80) : rnd(400);
}

static uint32_t
range(void)
{

	return rnd(3) ? 1 + rnd(4) : 1 + 60 * rnd(4);
}

static void
start(void)
{
	const char *s = getenv("T_STRING_RANDOM_SEED");

	seed = s != NULL ? strtoull(s, NULL, 0) : arc4random() | 1ULL << 40;
	printf("T_STRING_RANDOM_SEED=%#llx\n", (unsigned long long)seed);
	pagesize = (size_t)sysconf(_SC_PAGESIZE);
}

/* Sizes that mean no limit, too large to add to an address. */
static size_t
huge(void)
{

	return SIZE_MAX - (rnd(2) ? 0 : rnd(1 << 20));
}

ATF_TC_WITHOUT_HEAD(search);
ATF_TC_BODY(search, tc)
{
	start();
	char *space = region();

	for (int round = 0; round < ROUNDS; round++) {
		size_t n = length(), i, m;
		uint32_t rg = range();
		const char *s = string(space, n, rg), *first, *last;
		/* The functions take the character converted to char. */
		int c = (rnd(6) ? (int)(1 + rnd(rg)) : (int)rnd(256)) |
		    (rnd(2) ? 0 : (int)rnd(1 << 20) << 8);
		char ch = (char)c;

		ATF_REQUIRE_EQ(strlen(s), n);
		m = rnd((uint32_t)n + 3);
		ATF_REQUIRE_EQ(strnlen(s, m), m < n ? m : n);
		ATF_REQUIRE_EQ(strnlen(s, huge()), n);

		first = last = NULL;
		for (i = 0; i <= n; i++)
			if (s[i] == ch) {
				if (first == NULL)
					first = s + i;
				last = s + i;
			}
		ATF_REQUIRE_EQ(strchr(s, c), first);
		ATF_REQUIRE_EQ(strrchr(s, c), last);
		ATF_REQUIRE_EQ(strchrnul(s, c), first != NULL ? first : s + n);

		m = rnd((uint32_t)n + 2);
		first = last = NULL;
		for (i = 0; i < m; i++)
			if (s[i] == ch) {
				if (first == NULL)
					first = s + i;
				last = s + i;
			}
		ATF_REQUIRE_EQ(memchr(s, c, m), first);
		ATF_REQUIRE_EQ(memrchr(s, c, m), last);
	}
}

ATF_TC_WITHOUT_HEAD(compare);
ATF_TC_BODY(compare, tc)
{
	start();
	char *aspace = region(), *bspace = region();

	for (int round = 0; round < ROUNDS; round++) {
		size_t an = length(), bn = rnd(3) ? an : rnd((uint32_t)an + 4);
		size_t i, m;
		uint32_t rg = range();
		const char *a = string(aspace, an, rg);
		char *b = string(bspace, bn, rg);
		int want;

		/* Mostly equal, so that the difference comes late. */
		memcpy(b, a, an < bn ? an : bn);
		if (bn != 0 && rnd(2))
			b[rnd((uint32_t)bn)] = (char)(1 + rnd(255));

		for (i = 0; a[i] == b[i] && a[i] != '\0'; i++)
			continue;
		want = sign((unsigned char)a[i] - (unsigned char)b[i]);
		ATF_REQUIRE_EQ(sign(strcmp(a, b)), want);
		m = rnd(4) ? rnd((uint32_t)an + 3) : huge();
		ATF_REQUIRE_EQ(sign(strncmp(a, b, m)), i < m ? want : 0);

		m = rnd((uint32_t)(an < bn ? an : bn) + 2);
		for (i = 0; i < m && a[i] == b[i]; i++)
			continue;
		want = i < m ?
		    sign((unsigned char)a[i] - (unsigned char)b[i]) : 0;
		ATF_REQUIRE_EQ(sign(memcmp(a, b, m)), want);
		ATF_REQUIRE_EQ(bcmp(a, b, m) != 0, want != 0);
	}
}

ATF_TC_WITHOUT_HEAD(span);
ATF_TC_BODY(span, tc)
{
	start();
	char *space = region(), *setspace = region();

	for (int round = 0; round < ROUNDS; round++) {
		uint32_t rg = range();
		const char *s = string(space, length(), rg);
		const char *set = string(setspace, rnd(3) ? rnd(5) : rnd(40),
		    rnd(2) ? rg : 255);
		bool in[256] = { false };
		size_t i;

		for (i = 0; set[i] != '\0'; i++)
			in[(unsigned char)set[i]] = true;
		for (i = 0; in[(unsigned char)s[i]]; i++)
			continue;
		ATF_REQUIRE_EQ(strspn(s, set), i);
		in[0] = true;
		for (i = 0; !in[(unsigned char)s[i]]; i++)
			continue;
		ATF_REQUIRE_EQ(strcspn(s, set), i);
		ATF_REQUIRE_EQ(strpbrk(s, set), s[i] != '\0' ? s + i : NULL);
	}
}

/*
 * Run a copy to a destination of size bytes in both dspace and the model,
 * which then have to be the same everywhere.
 */
#define	COPY(size, call, model) do {					\
	size_t z = (size);						\
	char *d = place(dspace, z), *want = copy + (d - dspace);	\
	memset(dspace, 0x5a, SPACE);					\
	memset(copy, 0x5a, SPACE);					\
	model;								\
	call;								\
	ATF_REQUIRE_MSG(memcmp(dspace, copy, SPACE) == 0,		\
	    "%s: n=%zu size=%zu", #call, n, z);				\
} while (0)

ATF_TC_WITHOUT_HEAD(copy);
ATF_TC_BODY(copy, tc)
{
	start();
	char *space = region(), *dspace = region();
	char *copy = malloc(SPACE);

	ATF_REQUIRE(copy != NULL);
	for (int round = 0; round < ROUNDS / 5; round++) {
		size_t n = length(), p = rnd(70), q;
		uint32_t rg = range();
		const char *s = string(space, n, rg);
		char ch = (char)(1 + rnd(rg));

		COPY(n + 1, ATF_REQUIRE_EQ(stpcpy(d, s), d + n),
		    memcpy(want, s, n + 1));
		COPY(n + 1, ATF_REQUIRE_EQ(strcpy(d, s), d),
		    memcpy(want, s, n + 1));
		COPY(rnd((uint32_t)n + 8),
		    ATF_REQUIRE_EQ(stpncpy(d, s, z), d + (n < z ? n : z)),
		    (q = n < z ? n : z, memcpy(want, s, q),
		    memset(want + q, 0, z - q)));
		COPY(rnd((uint32_t)n + 8),
		    ATF_REQUIRE_EQ(strncpy(d, s, z), d),
		    (q = n < z ? n : z, memcpy(want, s, q),
		    memset(want + q, 0, z - q)));
		COPY(rnd((uint32_t)n + 8),
		    ATF_REQUIRE_EQ(strlcpy(d, s, z), n),
		    if (z != 0) {
			q = n < z - 1 ? n : z - 1;
			memcpy(want, s, q);
			want[q] = '\0';
		    });
		COPY(p + n + 1,
		    (memset(d, 'q', p), d[p] = '\0',
		    ATF_REQUIRE_EQ_FN(strcat(d, s), d)),
		    (memset(want, 'q', p), memcpy(want + p, s, n + 1)));
		COPY(n + 1, ATF_REQUIRE_EQ(strlcpy(d, s, huge()), n),
		    memcpy(want, s, n + 1));
		COPY(p + n + 1,
		    (memset(d, 'q', p), d[p] = '\0',
		    ATF_REQUIRE_EQ_FN(strlcat(d, s, huge()), p + n)),
		    (memset(want, 'q', p), memcpy(want + p, s, n + 1)));
		COPY(p + n + 1,
		    (memset(d, 'q', p), d[p] = '\0',
		    ATF_REQUIRE_EQ_FN(strncat(d, s, huge()), d)),
		    (memset(want, 'q', p), memcpy(want + p, s, n + 1)));
		q = rnd((uint32_t)n + 3);
		COPY(p + (q < n ? q : n) + 1,
		    (memset(d, 'q', p), d[p] = '\0',
		    ATF_REQUIRE_EQ_FN(strncat(d, s, q), d)),
		    (memset(want, 'q', p), memcpy(want + p, s, q < n ? q : n),
		    want[z - 1] = '\0'));
		COPY(p + 1 + rnd((uint32_t)n + 8),
		    (memset(d, 'q', p), d[p] = '\0',
		    ATF_REQUIRE_EQ_FN(strlcat(d, s, z), p + n)),
		    (memset(want, 'q', p), q = n < z - p - 1 ? n : z - p - 1,
		    memcpy(want + p, s, q), want[p + q] = '\0'));
		COPY(rnd((uint32_t)n + 2),
		    ATF_REQUIRE_EQ(memccpy(d, s, ch, z),
			q < z ? d + q + 1 : NULL),
		    { for (q = 0; q < z && s[q] != ch; q++)
			continue;
		    memcpy(want, s, q < z ? q + 1 : z); });
	}
}

/*
 * The byte after a string can belong to another thread: a copy must not
 * even write back the value that it had.
 */
static struct {
	_Alignas(8) char string[5];
	volatile unsigned char next;
} shared;
static atomic_bool copied;

static void *
counter(void *arg)
{

	for (unsigned n = 0; !copied; n++) {
		shared.next = (unsigned char)n;
		if (shared.next != (unsigned char)n)
			return shared.string;
	}
	return NULL;
}

/* Lengths around every size a version may treat on its own. */
static size_t
block(void)
{

	switch (rnd(8)) {
	case 0:
		return rnd((uint32_t)pagesize * 3 / 2);
	case 1:
		return rnd(700);
	default:
		return rnd(140);
	}
}

/*
 * memcpy, memmove, bcopy, memset and bzero: apart, overlapping either way,
 * aligned alike and not, next to unmapped pages.
 */
static void
memory_test(unsigned rounds, size_t (*size)(void))
{
	void *(*volatile copy)(void *, const void *, size_t) = memcpy;
	void *(*volatile move)(void *, const void *, size_t) = memmove;
	void *(*volatile set)(void *, int, size_t) = memset;
	void (*volatile bmove)(const void *, void *, size_t) = bcopy;
	void (*volatile zero)(void *, size_t) = bzero;
	start();
	char *sspace = region(), *dspace = region();
	unsigned char *was = malloc(SPACE), *is;

	ATF_REQUIRE(was != NULL);
	for (size_t i = 0; i < SPACE; i++)
		sspace[i] = dspace[i] = (char)rnd(256);

	for (unsigned r = 0; r < rounds; r++) {
		const size_t n = size();
		const unsigned what = rnd(5);
		const bool overlap = what <= 1 && rnd(2);
		char *d = place(dspace, n), *s;
		const int c = (int)rnd(1000) - 500;
		size_t at = d - dspace;

		if (overlap) {
			size_t far = rnd(rnd(4) ? 200 : (uint32_t)n + 1);

			/* Processors compare the offsets in a page. */
			if (n > pagesize / 2 && rnd(2))
				far = pagesize - 128 + rnd(256);

			if (rnd(2))
				s = d + MIN(far, SPACE - n - at);
			else
				s = d - MIN(far, at);
		} else {
			s = place(sspace, n);
			/* Aligned alike, for the versions that care. */
			if (rnd(4) == 0 && ((at ^ (s - sspace)) & 63) != 0 &&
			    SPACE - n >= 64)
				s = sspace + (at & 63) %
				    (SPACE - n - 63);
		}

		/* The model, a byte at a time. */
		for (size_t i = 0; i < SPACE; i++) {
			const volatile unsigned char *p =
			    (unsigned char *)dspace + i;

			if (i < at || i >= at + n)
				was[i] = *p;
			else if (what <= 2)
				was[i] = (unsigned char)s[i - at];
			else
				was[i] = what == 3 ? (unsigned char)c : 0;
		}
		switch (what) {
		case 0:
			ATF_REQUIRE(move(d, s, n) == d);
			break;
		case 1:
			bmove(s, d, n);
			break;
		case 2:
			ATF_REQUIRE(copy(d, s, n) == d);
			break;
		case 3:
			ATF_REQUIRE(set(d, c, n) == d);
			break;
		case 4:
			zero(d, n);
			break;
		}
		is = (unsigned char *)dspace;
		for (size_t i = 0; i < SPACE; i++)
			ATF_REQUIRE_MSG(is[i] == was[i], "function %u, "
			    "%zu bytes to %zu, %sfrom %td: byte %zu is %#x, "
			    "not %#x", what, n, at, overlap ? "overlapping "
			    : "", overlap ? s - dspace : s - sspace, i,
			    is[i], was[i]);
	}
	free(was);
}

ATF_TC_WITHOUT_HEAD(memory);
ATF_TC_BODY(memory, tc)
{

	memory_test(ROUNDS, block);
}

/* Lengths about those where versions change over to something else. */
static size_t
large(void)
{

	return ((size_t)1 << (12 + rnd(6))) - 200 + rnd(400);
}

ATF_TC_WITHOUT_HEAD(memory_large);
ATF_TC_BODY(memory_large, tc)
{

	pagesize = sysconf(_SC_PAGESIZE);
	npages = ((size_t)512 << 10) / pagesize;
	memory_test(500, large);
}

ATF_TC_WITHOUT_HEAD(neighbour);
ATF_TC_BODY(neighbour, tc)
{
	static const char src[8] = "abcd";
	const char *volatile from = src;
	char *volatile to = shared.string;
	pthread_t t;
	void *lost;

	if (sysconf(_SC_NPROCESSORS_ONLN) < 2)
		atf_tc_skip("needs two CPUs");
	for (int which = 0; which < 5; which++) {
		copied = false;
		ATF_REQUIRE_EQ(pthread_create(&t, NULL, counter, NULL), 0);
		for (int i = 0; i < 1000000; i++)
			switch (which) {
			case 0:
				strcpy(to, from);
				break;
			case 1:
				strncpy(to, from, sizeof(shared.string));
				break;
			case 2:
				strlcpy(to, from, sizeof(shared.string));
				break;
			case 3:
				stpcpy(to, from);
				break;
			case 4:
				memcpy(to, from, sizeof(shared.string));
				break;
			}
		copied = true;
		ATF_REQUIRE_EQ(pthread_join(t, &lost), 0);
		ATF_CHECK_MSG(lost == NULL, "copy %d undid a store to the "
		    "byte after the string", which);
	}
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, search);
	ATF_TP_ADD_TC(tp, compare);
	ATF_TP_ADD_TC(tp, span);
	ATF_TP_ADD_TC(tp, copy);
	ATF_TP_ADD_TC(tp, memory);
	ATF_TP_ADD_TC(tp, memory_large);
	ATF_TP_ADD_TC(tp, neighbour);
	return atf_no_error();
}
