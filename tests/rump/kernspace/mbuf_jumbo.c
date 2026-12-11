/*	$NetBSD$	*/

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
 * Tests of the jumbo mbuf clusters, run in the kernel: in a rump
 * kernel by tests/rump/rumpnet/t_mbuf_jumbo, in a booted kernel by the
 * mbuf_jumbo_tester module.  A test returns NULL or what failed.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/atomic.h>
#include <sys/cprng.h>
#include <sys/kthread.h>
#include <sys/mbuf.h>
#include <sys/proc.h>

#include "mbuf_jumbo_tests.h"

#define	_STR(x)	#x
#define	STR(x)	_STR(x)
#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" STR(__LINE__) ": " #cond;	      \
	} while (0)

/* Whether a page is larger than a cluster, so that the class exists. */
#define	HAVE_PAGE_CLASS	(MJUMPAGESIZE > MCLBYTES)

static bool
filled(const struct mbuf *m, u_char c)
{
	const u_char *p = mtod(m, const u_char *);
	int i;

	for (i = 0; i < m->m_len; i++) {
		if (p[i] != c)
			return false;
	}
	return true;
}

/*
 * A page-size cluster is a cluster: one writable buffer of the size
 * of a page, from the start of a page.
 */
static const char *
test_class(void)
{
	struct mbuf *m, *n;

	if (!HAVE_PAGE_CLASS)
		return NULL;

	m = m_getjcl(M_WAIT, MT_DATA, M_PKTHDR, MJUMPAGESIZE);
	CHECK(m != NULL);
	CHECK((m->m_flags & (M_EXT | M_EXT_CLUSTER | M_EXT_RW | M_PKTHDR)) ==
	    (M_EXT | M_EXT_CLUSTER | M_EXT_RW | M_PKTHDR));
	CHECK(m->m_ext.ext_size == MJUMPAGESIZE);
	CHECK(m->m_data == m->m_ext.ext_buf);
	CHECK(((vaddr_t)m->m_ext.ext_buf & PAGE_MASK) == 0);
	CHECK(m->m_ext.ext_free == NULL);
	CHECK(!M_READONLY(m));
	CHECK(m->m_len == 0);
	CHECK(M_TRAILINGSPACE(m) == MJUMPAGESIZE);
	m->m_len = m->m_pkthdr.len = MJUMPAGESIZE;
	memset(mtod(m, void *), 0x5a, m->m_len);
	CHECK(filled(m, 0x5a));
	m_freem(m);

	/* Without a packet header, and onto an mbuf that exists. */
	m = m_getjcl(M_DONTWAIT, MT_DATA, 0, MJUMPAGESIZE);
	CHECK(m != NULL);
	CHECK((m->m_flags & (M_EXT | M_PKTHDR)) == M_EXT);
	CHECK(m->m_ext.ext_size == MJUMPAGESIZE);
	n = m_get(M_WAIT, MT_DATA);
	CHECK(n != NULL);
	m_cljget(n, M_WAIT, MJUMPAGESIZE);
	CHECK((n->m_flags & M_EXT) != 0);
	CHECK(n->m_ext.ext_size == MJUMPAGESIZE);
	CHECK(n->m_ext.ext_buf != m->m_ext.ext_buf);
	m_freem(m);
	m_freem(n);

	/* The size of a cluster gives a cluster. */
	m = m_getjcl(M_WAIT, MT_DATA, M_PKTHDR, MCLBYTES);
	CHECK(m != NULL);
	CHECK(m->m_ext.ext_size == MCLBYTES);
	m_freem(m);
	return NULL;
}

/*
 * A freed page-size cluster goes back to its own pool: the cluster
 * pool does not hand it out.  On one CPU a pool gives out first what
 * was freed last, so a buffer that went to the wrong pool would be
 * the next one out of it.
 */
static const char *
test_pools(void)
{
	struct mbuf *m[32];
	char *buf;
	u_int i, wrong = 0;
	int bound;

	if (!HAVE_PAGE_CLASS)
		return NULL;

	bound = curlwp_bind();
	m[0] = m_getjcl(M_WAIT, MT_DATA, 0, MJUMPAGESIZE);
	buf = m[0] != NULL ? m[0]->m_ext.ext_buf : NULL;
	m_freem(m[0]);
	for (i = 0; i < __arraycount(m); i++) {
		m[i] = m_getcl(M_WAIT, MT_DATA, 0);
		if (m[i] != NULL && m[i]->m_ext.ext_buf >= buf &&
		    m[i]->m_ext.ext_buf < buf + MJUMPAGESIZE)
			wrong++;
	}
	for (i = 0; i < __arraycount(m); i++)
		m_freem(m[i]);

	/* And the other way round. */
	m[0] = m_getcl(M_WAIT, MT_DATA, 0);
	buf = m[0] != NULL ? m[0]->m_ext.ext_buf : NULL;
	m_freem(m[0]);
	for (i = 0; i < __arraycount(m); i++) {
		m[i] = m_getjcl(M_WAIT, MT_DATA, 0, MJUMPAGESIZE);
		if (m[i] != NULL && buf >= m[i]->m_ext.ext_buf &&
		    buf < m[i]->m_ext.ext_buf + MJUMPAGESIZE)
			wrong++;
	}
	for (i = 0; i < __arraycount(m); i++)
		m_freem(m[i]);
	curlwp_bindx(bound);

	CHECK(buf != NULL);
	CHECK(wrong == 0);
	return NULL;
}

/*
 * m_get2() gives the smallest of mbuf, cluster and page-size cluster
 * that holds the bytes in one piece, and nothing beyond a page.
 */
static const char *
test_get2(void)
{
	static const int with[] = { 0, M_PKTHDR };
	struct mbuf *m;
	u_int i;
	int inmbuf, flags;

	for (i = 0; i < __arraycount(with); i++) {
		flags = with[i];
		inmbuf = flags ? MHLEN : MLEN;

		m = m_get2(0, M_WAIT, MT_DATA, flags);
		CHECK(m != NULL && (m->m_flags & M_EXT) == 0);
		CHECK((m->m_flags & M_PKTHDR) == flags);
		m_freem(m);

		m = m_get2(inmbuf, M_WAIT, MT_DATA, flags);
		CHECK(m != NULL && (m->m_flags & M_EXT) == 0);
		CHECK(M_TRAILINGSPACE(m) >= inmbuf);
		m_freem(m);

		m = m_get2(inmbuf + 1, M_WAIT, MT_DATA, flags);
		CHECK(m != NULL && (m->m_flags & M_EXT) != 0);
		CHECK(m->m_ext.ext_size == MCLBYTES);
		CHECK((m->m_flags & M_PKTHDR) == flags);
		m_freem(m);

		m = m_get2(MCLBYTES, M_WAIT, MT_DATA, flags);
		CHECK(m != NULL && m->m_ext.ext_size == MCLBYTES);
		m_freem(m);

		m = m_get2(MCLBYTES + 1, M_WAIT, MT_DATA, flags);
		if (HAVE_PAGE_CLASS) {
			CHECK(m != NULL && (m->m_flags & M_EXT) != 0);
			CHECK(m->m_ext.ext_size == MJUMPAGESIZE);
			CHECK((m->m_flags & M_PKTHDR) == flags);
			CHECK(M_TRAILINGSPACE(m) == MJUMPAGESIZE);
			m_freem(m);

			m = m_get2(MJUMPAGESIZE, M_DONTWAIT, MT_DATA, flags);
			CHECK(m != NULL && m->m_ext.ext_size == MJUMPAGESIZE);
			m_freem(m);
		} else
			CHECK(m == NULL);

		m = m_get2(MAX(MJUMPAGESIZE, MCLBYTES) + 1, M_WAIT, MT_DATA,
		    flags);
		CHECK(m == NULL);
	}
	return NULL;
}

/*
 * Copies of an mbuf share its page-size cluster, read-only while
 * shared, and the cluster goes back to its pool with the last of
 * them, whichever that is.
 */
static const char *
test_share(void)
{
	struct mbuf *m, *n, *o;
	char *buf;
	int order;

	if (!HAVE_PAGE_CLASS)
		return NULL;

	for (order = 0; order < 3; order++) {
		m = m_getjcl(M_WAIT, MT_DATA, M_PKTHDR, MJUMPAGESIZE);
		CHECK(m != NULL);
		buf = m->m_ext.ext_buf;
		m->m_len = m->m_pkthdr.len = MJUMPAGESIZE;
		memset(mtod(m, void *), 0xa5, m->m_len);

		n = m_copym(m, 0, M_COPYALL, M_WAIT);
		CHECK(n != NULL);
		o = m_copym(m, 100, MJUMPAGESIZE - 100, M_WAIT);
		CHECK(o != NULL);
		CHECK(n->m_ext.ext_buf == buf && o->m_ext.ext_buf == buf);
		CHECK(n->m_ext.ext_size == MJUMPAGESIZE);
		CHECK(o->m_data == buf + 100);
		CHECK(M_READONLY(m) && M_READONLY(n) && M_READONLY(o));
		CHECK(filled(n, 0xa5) && filled(o, 0xa5));

		switch (order) {
		case 0:
			m_freem(m); m_freem(n);
			CHECK(filled(o, 0xa5));
			CHECK(!M_READONLY(o));
			m_freem(o);
			break;
		case 1:
			m_freem(o); m_freem(n);
			CHECK(filled(m, 0xa5));
			CHECK(!M_READONLY(m));
			m_freem(m);
			break;
		default:
			m_freem(n); m_freem(m);
			CHECK(filled(o, 0xa5));
			m_freem(o);
			break;
		}
	}
	return NULL;
}

/*
 * Threads take, fill, copy and free page-size clusters and clusters
 * at once.  No buffer is ever seen with another thread's bytes in it.
 */
#define	NSTRESS		8
#define	NHELD		16
#define	NROUNDS		4000

struct stress {
	lwp_t		*l;
	u_int		id;
	volatile u_int	bad;
};

static void
stress_thread(void *arg)
{
	struct stress *s = arg;
	struct mbuf *held[NHELD], *m, *n;
	const u_char c = 0x10 + s->id;
	u_int i, k, r;

	memset(held, 0, sizeof(held));
	for (i = 0; i < NROUNDS; i++) {
		r = cprng_fast32();
		k = r % NHELD;
		if (held[k] != NULL) {
			if (!filled(held[k], c))
				atomic_inc_uint(&s->bad);
			m_freem(held[k]);
			held[k] = NULL;
		}
		m = m_get2((r & 0x100) ? MJUMPAGESIZE : MCLBYTES,
		    M_DONTWAIT, MT_DATA, (r & 0x200) ? M_PKTHDR : 0);
		if (m == NULL)
			continue;
		m->m_len = M_TRAILINGSPACE(m);
		memset(mtod(m, void *), c, m->m_len);
		if ((r & 0x400) != 0) {
			/* Keep the copy; the cluster outlives its mbuf. */
			n = m_copym(m, 0, m->m_len, M_DONTWAIT);
			m_freem(m);
			m = n;
		}
		held[k] = m;
		if ((i & 0xff) == 0)
			kpause("mbjtest", false, 1, NULL);
	}
	for (k = 0; k < NHELD; k++) {
		if (held[k] != NULL) {
			if (!filled(held[k], c))
				atomic_inc_uint(&s->bad);
			m_freem(held[k]);
		}
	}
	kthread_exit(0);
}

static const char *
test_stress(void)
{
	struct stress s[NSTRESS];
	u_int i, bad = 0;
	int error;

	memset(s, 0, sizeof(s));
	for (i = 0; i < NSTRESS; i++) {
		s[i].id = i;
		error = kthread_create(PRI_NONE,
		    KTHREAD_MPSAFE | KTHREAD_MUSTJOIN, NULL, stress_thread,
		    &s[i], &s[i].l, "mbjtest%u", i);
		if (error)
			panic("kthread_create: %d", error);
	}
	for (i = 0; i < NSTRESS; i++) {
		kthread_join(s[i].l);
		bad += s[i].bad;
	}
	CHECK(bad == 0);
	return NULL;
}

const struct mbuf_jumbo_test mbuf_jumbo_tests[] = {
	{ "class",	test_class },
	{ "pools",	test_pools },
	{ "get2",	test_get2 },
	{ "share",	test_share },
	{ "stress",	test_stress },
	{ NULL,		NULL }
};

const char *
mbuf_jumbo_test_run(const char *name)
{
	const struct mbuf_jumbo_test *t;

	for (t = mbuf_jumbo_tests; t->name != NULL; t++) {
		if (strcmp(t->name, name) == 0)
			return t->fn();
	}
	return "no such test";
}

void
rumptest_mbuf_jumbo(const char *name)
{
	const char *msg;

	msg = mbuf_jumbo_test_run(name);
	if (msg != NULL)
		panic("mbuf_jumbo test %s: %s", name, msg);
}
