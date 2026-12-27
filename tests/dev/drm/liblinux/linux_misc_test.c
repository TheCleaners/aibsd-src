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
 * Kernel-side tests of small drm2 Linux compat helpers (strings, lists,
 * overflow checks, ordering macros, static definitions); see
 * drm_linux_tests.h.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kthread.h>

#include <linux/math64.h>
#include <linux/atomic.h>
#include <linux/compiler.h>
#include <linux/fs.h>
#include <linux/hrtimer.h>
#include <linux/idr.h>
#include <linux/printk.h>
#include <linux/kfifo.h>
#include <linux/radix-tree.h>
#include <linux/ratelimit.h>
#include <linux/bitmap.h>
#include <linux/time.h>
#include <linux/kdev_t.h>
#include <linux/list.h>
#include <linux/llist.h>
#include <linux/maple_tree.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/overflow.h>
#include <linux/pseudo_fs.h>
#include <linux/seq_file.h>
#include <linux/slab.h>
#include <linux/spinlock.h>
#include <linux/scatterlist.h>
#include <linux/srcu.h>
#include <linux/static_init_netbsd.h>
#include <linux/string.h>
#include <linux/string_helpers.h>
#include <linux/tasklet.h>
#include <linux/timer.h>
#include <linux/workqueue.h>
#include <linux/ww_mutex.h>
#include <linux/xarray.h>

#include "drm_linux_tests.h"

extern struct module *const initcall_other_file; /* linux_initcall_test.c */
struct module *const initcall_other_file = THIS_MODULE;

#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" ___STRING(__LINE__) ": " #cond;   \
	} while (0)

const char *
drm_linux_test_misc_strings(void)
{
	char buf[6], big[16];
	const char *s = "abc=def";

	/* Two-argument strscpy takes the array's size.  */
	CHECK(strscpy(buf, "hello") == 5);
	CHECK(strcmp(buf, "hello") == 0);
	CHECK(strscpy(buf, "toolong") == -E2BIG);
	CHECK(strcmp(buf, "toolo") == 0);
	CHECK(strscpy(buf, "ab", 2) == -E2BIG);
	CHECK(strcmp(buf, "a") == 0);
	memset(big, 'x', sizeof(big));
	CHECK(strscpy_pad(big, "hi") == 2);
	CHECK(big[2] == '\0' && big[15] == '\0');

	/* strnchr looks at most count bytes, and stops at NUL.  */
	CHECK(strnchr(s, 7, '=') == s + 3);
	CHECK(strnchr(s, 3, '=') == NULL);
	CHECK(strnchr(s, 100, 'z') == NULL);
	CHECK(strnchr(s, 100, 'f') == s + 6);

	/* strtomem_pad fills a fixed array without a NUL, then pads.  */
	{
		char mem[4];

		strtomem_pad(mem, "ab", ' ');
		CHECK(memcmp(mem, "ab  ", 4) == 0);
		strtomem_pad(mem, "abcdef", 0);
		CHECK(memcmp(mem, "abcd", 4) == 0);
	}
	CHECK(strcmp(str_yes_no(true), "yes") == 0);
	CHECK(strcmp(str_no_yes(true), "no") == 0);
	CHECK(strcmp(str_plural(1), "") == 0);
	CHECK(strcmp(str_plural(2), "s") == 0);
	return NULL;
}

/*
 * Small APIs from the 7.3 gaps batch: atomic_dec_and_mutex_lock,
 * ksize, device numbers, ida_alloc_min, pseudo-fs pins, hrtimer expiry.
 */
static int
dummy_show(struct seq_file *m, void *v)
{
	(void)m; (void)v;
	return 0;
}
DEFINE_SHOW_ATTRIBUTE(dummy);

const char *
drm_linux_test_misc_small(void)
{
	struct mutex lock;
	atomic_t count;
	void *p;
	struct ida ida;
	struct file_system_type fstype = { .name = "test" };
	struct vfsmount *mnt = NULL;
	int pins = 0, id;
	struct hrtimer hrt;

	drm_linux_test_setup();

	/* Only the last decrement takes the lock, and returns holding it. */
	mutex_init(&lock);
	atomic_set(&count, 2);
	CHECK(!atomic_dec_and_mutex_lock(&count, &lock));
	CHECK(!mutex_is_locked(&lock));
	CHECK(atomic_dec_and_mutex_lock(&count, &lock));
	CHECK(mutex_is_locked(&lock));
	CHECK(atomic_read(&count) == 0);
	mutex_unlock(&lock);
	mutex_destroy(&lock);

	/* ksize reports at least what kmalloc was asked for.  */
	p = kmalloc(37, GFP_KERNEL);
	CHECK(p != NULL && ksize(p) >= 37);
	kfree(p);
	CHECK(ksize(NULL) == 0);

	/* Device numbers.  */
	CHECK(MAJOR(MKDEV(226, 128)) == 226);
	CHECK(MINOR(MKDEV(226, 128)) == 128);
	CHECK(old_encode_dev(MKDEV(226, 1)) == ((226 << 8) | 1));
	CHECK(((1 << MINORBITS) - 1) == MINORMASK);

	/* ida_alloc_min starts at min.  */
	ida_init(&ida);
	id = ida_alloc_min(&ida, 192, GFP_KERNEL);
	CHECK(id == 192);
	CHECK(ida_alloc_min(&ida, 192, GFP_KERNEL) == 193);
	ida_free(&ida, 193);
	ida_free(&ida, 192);
	ida_destroy(&ida);

	/* Pseudo-fs pins count, and the mount has a superblock.  */
	CHECK(simple_pin_fs(&fstype, &mnt, &pins) == 0);
	CHECK(mnt != NULL && mnt->mnt_sb != NULL && pins == 1);
	CHECK(simple_pin_fs(&fstype, &mnt, &pins) == 0 && pins == 2);
	simple_release_fs(&mnt, &pins);
	CHECK(mnt != NULL && pins == 1);
	simple_release_fs(&mnt, &pins);
	CHECK(mnt == NULL && pins == 0);

	/* The expiry is where Linux code reads it.  */
	hrtimer_setup(&hrt, NULL, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
	hrtimer_set_expires(&hrt, ns_to_ktime(5000000));
	CHECK(ktime_to_ms(hrt.node.expires) == 5);
	hrtimer_cancel(&hrt);

	(void)&dummy_fops;	/* no debugfs: compiles, inert */
	return NULL;
}

struct item {
	struct list_head	head;
	int			n;
};

const char *
drm_linux_test_misc_lists(void)
{
	struct item it[5];
	struct list_head list, cut;
	struct llist_node node;
	struct item *p;
	int i, n;

	INIT_LIST_HEAD(&list);
	for (i = 0; i < 5; i++) {
		it[i].n = i;
		list_add_tail(&it[i].head, &list);
	}
	/* Cut [0, 1, 2] before 3.  */
	list_cut_before(&cut, &list, &it[3].head);
	n = 0;
	list_for_each_entry(p, &cut, head)
		CHECK(p->n == n++);
	CHECK(n == 3);
	list_for_each_entry(p, &list, head)
		CHECK(p->n == n++);
	CHECK(n == 5);
	/* Cutting before the first entry moves nothing.  */
	list_cut_before(&cut, &list, list.next);
	CHECK(list_empty(&cut));
	CHECK(list_first_entry(&list, struct item, head)->n == 3);

	init_llist_node(&node);
	CHECK(!llist_on_list(&node));
	node.next = NULL;
	CHECK(llist_on_list(&node));

	/* Ranges: [start, start + size) within [0, max).  */
	CHECK(!range_overflows(0u, 10u, 10u));
	CHECK(range_overflows(1u, 10u, 10u));
	CHECK(range_overflows(10u, 0u, 10u));
	CHECK(!range_end_overflows(10u, 0u, 10u));
	CHECK(range_overflows((uint64_t)UINT64_MAX - 1, (uint64_t)4,
		(uint64_t)UINT64_MAX));
	CHECK(range_overflows_t(uint32_t, 5, 6, 10));

	/* Release/acquire through pointers.  */
	n = 0;
	smp_store_release(&n, 42);
	CHECK(smp_load_acquire(&n) == 42);
	return NULL;
}

static DEFINE_MUTEX(misc_mutex);
static DEFINE_SPINLOCK(misc_spin);
DEFINE_STATIC_SRCU(misc_srcu);

const char *
drm_linux_test_misc_static(void)
{
	int idx;

	drm_linux_test_setup();
	LINUX_STATIC_INIT_RUN();

	mutex_lock(&misc_mutex);
	CHECK(mutex_is_locked(&misc_mutex));
	mutex_unlock(&misc_mutex);

	spin_lock(&misc_spin);
	CHECK(spin_is_locked(&misc_spin));
	spin_unlock(&misc_spin);

	idx = srcu_read_lock(&misc_srcu);
	srcu_read_unlock(&misc_srcu, idx);
	synchronize_srcu(&misc_srcu);

	LINUX_STATIC_FINI_RUN();
	return NULL;
}

/* Byte FIFOs: partial transfers, wrap-around, peek, full, reset.  */
const char *
drm_linux_test_misc_kfifo(void)
{
	struct kfifo fifo;
	char in[16], out[16];
	unsigned i;

	for (i = 0; i < sizeof(in); i++)
		in[i] = 'a' + i;
	CHECK(kfifo_alloc(&fifo, 8, GFP_KERNEL) == 0);
	CHECK(kfifo_is_empty(&fifo) && kfifo_avail(&fifo) == 8);

	/* Into an empty FIFO; then out part of it.  */
	CHECK(kfifo_in(&fifo, in, 5) == 5);
	CHECK(kfifo_len(&fifo) == 5);
	CHECK(kfifo_out(&fifo, out, 3) == 3);
	CHECK(memcmp(out, "abc", 3) == 0);

	/* 2 left (de); 6 more fit, wrapping around the end.  */
	CHECK(kfifo_in(&fifo, in + 5, 10) == 6);
	CHECK(kfifo_is_full(&fifo) && kfifo_len(&fifo) == 8);
	CHECK(kfifo_in(&fifo, in, 1) == 0);
	CHECK(kfifo_out_peek(&fifo, out, 2) == 2);
	CHECK(memcmp(out, "de", 2) == 0 && kfifo_len(&fifo) == 8);
	CHECK(kfifo_out(&fifo, out, 16) == 8);
	CHECK(memcmp(out, "defghijk", 8) == 0);
	CHECK(kfifo_is_empty(&fifo));
	CHECK(kfifo_out(&fifo, out, 1) == 0);

	CHECK(kfifo_in(&fifo, in, 4) == 4);
	kfifo_reset(&fifo);
	CHECK(kfifo_is_empty(&fifo) && kfifo_avail(&fifo) == 8);
	kfifo_free(&fifo);
	return NULL;
}

/* kstrto*, time64_to_tm, rate limits, bitmaps.  */
const char *
drm_linux_test_misc_parse(void)
{
	unsigned u;
	uint8_t byte;
	int i;
	unsigned long long ull;
	struct tm tm;
	struct ratelimit_state rs;
	DECLARE_BITMAP(a, 128);
	DECLARE_BITMAP(b, 128);
	uint32_t arr[3];

	CHECK(kstrtouint("42\n", 10, &u) == 0 && u == 42);
	CHECK(kstrtouint("0x1f", 0, &u) == 0 && u == 31);
	CHECK(kstrtouint("017", 0, &u) == 0 && u == 15);
	CHECK(kstrtouint("", 10, &u) == -EINVAL);
	CHECK(kstrtouint("12a", 10, &u) == -EINVAL);
	CHECK(kstrtouint("12\n\n", 10, &u) == -EINVAL);
	CHECK(kstrtou8("255", 10, &byte) == 0 && byte == 255);
	CHECK(kstrtou8("256", 10, &byte) == -ERANGE);
	CHECK(kstrtoint("-5", 10, &i) == 0 && i == -5);
	CHECK(kstrtoint("-2147483649", 10, &i) == -ERANGE);
	CHECK(kstrtoull("18446744073709551615", 10, &ull) == 0 &&
	    ull == 18446744073709551615ULL);
	CHECK(kstrtoull("18446744073709551616", 10, &ull) == -ERANGE);

	/* The epoch was a Thursday.  */
	time64_to_tm(0, 0, &tm);
	CHECK(tm.tm_year == 70 && tm.tm_mon == 0 && tm.tm_mday == 1 &&
	    tm.tm_wday == 4 && tm.tm_yday == 0 && tm.tm_hour == 0);
	/* 2000-02-29 (a leap day in a century leap year), a Tuesday.  */
	time64_to_tm(951782400, 0, &tm);
	CHECK(tm.tm_year == 100 && tm.tm_mon == 1 && tm.tm_mday == 29 &&
	    tm.tm_wday == 2 && tm.tm_yday == 59);
	/* 2024-02-29 12:34:56, a Thursday.  */
	time64_to_tm(1709164800 + 12*3600 + 34*60 + 56, 0, &tm);
	CHECK(tm.tm_year == 124 && tm.tm_mon == 1 && tm.tm_mday == 29 &&
	    tm.tm_hour == 12 && tm.tm_min == 34 && tm.tm_sec == 56 &&
	    tm.tm_wday == 4);
	/* Before the epoch: 1969-12-31 23:59:59.  */
	time64_to_tm(-1, 0, &tm);
	CHECK(tm.tm_year == 69 && tm.tm_mon == 11 && tm.tm_mday == 31 &&
	    tm.tm_sec == 59 && tm.tm_wday == 3);

	/* At most burst events per interval; the rest are missed.  */
	ratelimit_state_init(&rs, 1000*hz, 2);
	CHECK(__ratelimit(&rs));
	CHECK(__ratelimit(&rs));
	CHECK(!__ratelimit(&rs));
	CHECK(rs.missed == 1);
	ratelimit_state_reset_interval(&rs, 1000*hz);
	CHECK(__ratelimit(&rs));

	/* Bitmaps.  */
	memset(a, 0, sizeof(a));
	memset(b, 0, sizeof(b));
	bitmap_fill(a, 70);
	CHECK(bitmap_full(a, 70) && bitmap_weight(a, 70) == 70);
	CHECK(!bitmap_full(a, 71));
	bitmap_write(b, 0x5, 66, 3);
	CHECK(bitmap_read(b, 66, 3) == 0x5);
	CHECK(bitmap_intersects(a, b, 70));
	memset(a, 0, sizeof(a));
	CHECK(!bitmap_intersects(a, b, 70));
	arr[0] = 0x80000001U;
	arr[1] = 0x2U;
	arr[2] = 0xffffffffU;
	/* Against the same done bit by bit, over word boundaries. */
	for (i = 0; i < 200; i++) {
		unsigned long x[4], y[4], d[4];
		const unsigned n = 1 + i, s = (i * 37) % (n + 3);
		unsigned j, last = n;
		bool any = false, rest = false, same = true;

		for (j = 0; j < 4; j++) {
			x[j] = (0x9e3779b97f4a7c15UL * (i + 1)) >> (j * 7);
			y[j] = j % 2 ? x[j] : ~x[j] << (i % 64);
		}
		for (j = 0; j < n; j++) {
			any |= test_bit(j, x) && test_bit(j, y);
			rest |= test_bit(j, x) && !test_bit(j, y);
			same &= test_bit(j, x) == test_bit(j, y);
			if (test_bit(j, x))
				last = j;
		}
		CHECK(bitmap_and(d, x, y, n) == any);
		CHECK(bitmap_andnot(d, x, y, n) == rest);
		CHECK(bitmap_equal(x, y, n) == same);
		CHECK(find_last_bit(x, n) == last);
		bitmap_xor(d, x, y, n);
		for (j = 0; j < n; j++)
			CHECK(test_bit(j, d) == (test_bit(j, x) !=
			    test_bit(j, y)));
		bitmap_shift_left(d, x, s, n);
		for (j = 0; j < n; j++)
			CHECK(test_bit(j, d) == (j >= s && test_bit(j - s, x)));
	}
	bitmap_from_arr32(a, arr, 66);
	CHECK(bitmap_read(a, 0, 1) == 1 && bitmap_read(a, 31, 1) == 1 &&
	    bitmap_read(a, 33, 1) == 1 && bitmap_weight(a, 66) == 5);
	memset(arr, 0, sizeof(arr));
	bitmap_to_arr32(arr, a, 66);
	CHECK(arr[0] == 0x80000001U && arr[1] == 0x2U && arr[2] == 0x3U);
	return NULL;
}

static const char *
printk_vaf(char *buf, size_t size, const char *fmt, ...)
{
	struct va_format vaf;
	va_list va;

	va_start(va, fmt);
	vaf.fmt = fmt;
	vaf.va = &va;
	linux_snprintf(buf, size, "[%s] %pV!", "drm", &vaf);
	va_end(va);
	return buf;
}

/* Linux's printf extensions, and ordinary conversions around them.  */
const char *
drm_linux_test_misc_printk(void)
{
	char buf[128];
	const uint8_t bytes[] = { 0xde, 0xad, 0xbe, 0xef };
	const uint32_t fourcc = 'X' | ('R' << 8) | ('2' << 16) | ('4' << 24);
	const uint64_t addr = 0x12345678abcULL;
	int n;

	/* Nested format.  */
	CHECK(strcmp(printk_vaf(buf, sizeof(buf), "%d-%s", 42, "x"),
	    "[drm] 42-x!") == 0);
	/* Error pointers by name; others as numbers.  */
	linux_snprintf(buf, sizeof(buf), "%pe %pe", ERR_PTR(-ENOMEM),
	    ERR_PTR(-4000));
	CHECK(strcmp(buf, "-ENOMEM -4000") == 0);
	/* Hex bytes, length in the field width.  */
	linux_snprintf(buf, sizeof(buf), "%4ph|%*phC|%3phN", bytes, 2, bytes,
	    bytes);
	CHECK(strcmp(buf, "de ad be ef|de:ad|deadbe") == 0);
	/* Four-character codes.  */
	linux_snprintf(buf, sizeof(buf), "%p4cc", &fourcc);
	CHECK(strcmp(buf, "XR24 little-endian (0x34325258)") == 0);
	/* Addresses.  */
	linux_snprintf(buf, sizeof(buf), "%pad", &addr);
	CHECK(strcmp(buf, "0x0000012345678abc") == 0);
	/* Ordinary conversions with *, lengths, %%.  */
	linux_snprintf(buf, sizeof(buf), "%*d|%-4s|%.*s|%lld|%zu|%x|%%|%c",
	    5, 42, "ab", 2, "xyz", -7LL, (size_t)9, 255U, 'q');
	CHECK(strcmp(buf, "   42|ab  |xy|-7|9|ff|%|q") == 0);
	/* Truncation returns the full length, and terminates.  */
	n = linux_snprintf(buf, 5, "%s", "abcdefgh");
	CHECK(n == 8 && strcmp(buf, "abcd") == 0);
	/* Plain %p followed by punctuation stays a pointer.  */
	linux_snprintf(buf, sizeof(buf), "%p.", (void *)0x1000);
	CHECK(buf[strlen(buf) - 1] == '.');
	return NULL;
}

/* idr_alloc with and without idr_preload, as Linux allows both.  */
const char *
drm_linux_test_misc_idr(void)
{
	struct idr idr;
	int a, b, c, x = 1, y = 2, z = 3;

	drm_linux_test_setup();
	idr_init(&idr);
	/* No preload: idr_alloc allocates as gfp allows.  */
	a = idr_alloc(&idr, &x, 1, 0, GFP_KERNEL);
	CHECK(a == 1);
	/* Preloaded, as NetBSD's older callers do.  */
	idr_preload(GFP_KERNEL);
	b = idr_alloc(&idr, &y, 1, 0, GFP_NOWAIT);
	idr_preload_end();
	CHECK(b == 2);
	/* A full range fails without leaking or keeping the node.  */
	c = idr_alloc(&idr, &z, 1, 3, GFP_KERNEL);
	CHECK(c == -ENOSPC);
	CHECK(idr_find(&idr, a) == &x && idr_find(&idr, b) == &y);
	idr_remove(&idr, a);
	idr_remove(&idr, b);
	idr_destroy(&idr);
	return NULL;
}

static int idr_seen[8];

static int
idr_count(int id, void *p, void *arg)
{

	if (p == NULL)
		return -EINVAL;		/* Linux never passes NULL */
	if (id >= 0 && id < (int)__arraycount(idr_seen))
		idr_seen[id]++;
	return 0;
}

/*
 * An id whose entry is NULL -- reserved (idr_alloc with NULL) or
 * emptied (idr_replace with NULL, as vgem does with a signalled fence)
 * -- stays allocated but is skipped by the walks: Linux's idr_for_each
 * and idr_get_next visit only present entries.
 */
const char *
drm_linux_test_misc_idr_null(void)
{
	struct idr idr;
	void *p;
	int a, b, c, id, x = 1, z = 3;

	drm_linux_test_setup();
	idr_init(&idr);
	a = idr_alloc(&idr, &x, 1, 0, GFP_KERNEL);
	b = idr_alloc(&idr, NULL, 1, 0, GFP_KERNEL);	/* reserved */
	c = idr_alloc(&idr, &z, 1, 0, GFP_KERNEL);
	CHECK(a == 1 && b == 2 && c == 3);
	CHECK(idr_replace(&idr, NULL, c) == &z);	/* emptied */

	memset(idr_seen, 0, sizeof(idr_seen));
	CHECK(idr_for_each(&idr, idr_count, NULL) == 0);
	CHECK(idr_seen[a] == 1 && idr_seen[b] == 0 && idr_seen[c] == 0);

	/* idr_get_next steps over NULL entries to the next present one. */
	id = 2;
	CHECK(idr_get_next(&idr, &id) == NULL);
	CHECK(idr_replace(&idr, &z, c) == NULL);
	id = 2;
	p = idr_get_next(&idr, &id);
	CHECK(p == &z && id == c);

	/* The NULL ids are still allocated: not handed out again.  */
	CHECK(idr_alloc(&idr, &x, b, b + 1, GFP_KERNEL) == -ENOSPC);

	idr_remove(&idr, a);
	idr_remove(&idr, b);
	idr_remove(&idr, c);
	idr_destroy(&idr);
	return NULL;
}

/*
 * The maple tree range map: walks that report gaps, stores that trim
 * and split what they overlap, erasing while iterating, ULONG_MAX.
 */
const char *
drm_linux_test_misc_maple(void)
{
	struct maple_tree mt;
	int a, b, c, d;
	void *e;
	unsigned n;

	drm_linux_test_setup();
	mt_init_flags(&mt, 0);
	CHECK(mtree_empty(&mt));

	{	/* [10, 19] -> a, [30, 39] -> b */
		MA_STATE(mas, &mt, 10, 19);
		CHECK(mas_store_gfp(&mas, &a, GFP_KERNEL) == 0);
		mas.index = 30; mas.last = 39;
		CHECK(mas_store_gfp(&mas, &b, GFP_KERNEL) == 0);
	}
	CHECK(!mtree_empty(&mt));
	CHECK(mtree_load(&mt, 10) == &a && mtree_load(&mt, 19) == &a);
	CHECK(mtree_load(&mt, 20) == NULL && mtree_load(&mt, 35) == &b);

	{	/* A walk in a range gives the range; in a gap, the gap.  */
		MA_STATE(mas, &mt, 15, 15);
		CHECK(mas_walk(&mas) == &a && mas.index == 10 && mas.last == 19);
		mas.index = 25;
		CHECK(mas_walk(&mas) == NULL);
		CHECK(mas.index == 20 && mas.last == 29);
		mas.index = 5;
		CHECK(mas_walk(&mas) == NULL && mas.index == 0 && mas.last == 9);
		mas.index = 100;
		CHECK(mas_walk(&mas) == NULL);
		CHECK(mas.index == 40 && mas.last == ULONG_MAX);
	}

	{	/* Storing [15, 34] trims a to [10, 14], b to [35, 39].  */
		MA_STATE(mas, &mt, 15, 34);
		CHECK(mas_store_gfp(&mas, &c, GFP_KERNEL) == 0);
	}
	CHECK(mtree_load(&mt, 14) == &a && mtree_load(&mt, 15) == &c);
	CHECK(mtree_load(&mt, 34) == &c && mtree_load(&mt, 35) == &b);

	{	/* Storing inside c splits it in two.  */
		MA_STATE(mas, &mt, 20, 24);
		CHECK(mas_store_gfp(&mas, &d, GFP_KERNEL) == 0);
	}
	CHECK(mtree_load(&mt, 19) == &c && mtree_load(&mt, 20) == &d);
	CHECK(mtree_load(&mt, 24) == &d && mtree_load(&mt, 25) == &c);

	{	/* In order: a c d c b; find from inside a range starts there. */
		MA_STATE(mas, &mt, 12, 0);
		void *want[] = { &a, &c, &d, &c, &b };
		n = 0;
		mas_for_each(&mas, e, ULONG_MAX) {
			CHECK(n < __arraycount(want) && e == want[n]);
			n++;
		}
		CHECK(n == 5);
	}
	{	/* max stops before ranges that start after it.  */
		MA_STATE(mas, &mt, 0, 0);
		n = 0;
		mas_for_each(&mas, e, 22)
			n++;
		CHECK(n == 3);			/* a, c, d */
	}
	{	/* Storing NULL unmaps.  */
		MA_STATE(mas, &mt, 20, 24);
		CHECK(mas_store_gfp(&mas, NULL, GFP_KERNEL) == 0);
		CHECK(mtree_load(&mt, 22) == NULL);
	}
	{	/* The top of the range: [ULONG_MAX - 1, ULONG_MAX].  */
		MA_STATE(mas, &mt, ULONG_MAX - 1, ULONG_MAX);
		CHECK(mas_store_gfp(&mas, &d, GFP_KERNEL) == 0);
		CHECK(mtree_load(&mt, ULONG_MAX) == &d);
	}
	{	/* Erasing every entry while iterating.  */
		MA_STATE(mas, &mt, 0, 0);
		n = 0;
		mas_for_each(&mas, e, ULONG_MAX) {
			CHECK(mas_erase(&mas) == e);
			n++;
		}
		CHECK(n == 5);			/* a c c b d */
	}
	CHECK(mtree_empty(&mt));
	__mt_destroy(&mt);
	return NULL;
}

static struct {
	unsigned	fired;
	unsigned	stop_after;
	ktime_t		period;
	uint64_t	overruns;
} hrt_state;

/* A periodic timer, as DRM's vblank timer: forward from now, restart.  */
static enum hrtimer_restart
hrt_periodic(struct hrtimer *hrt)
{

	if (++hrt_state.fired >= hrt_state.stop_after)
		return HRTIMER_NORESTART;
	hrt_state.overruns += hrtimer_forward_now(hrt, hrt_state.period);
	return HRTIMER_RESTART;
}

/*
 * hrtimers: the expiry is absolute; relative starts count from now; a
 * timer that forwards itself and restarts keeps firing (DRM's software
 * vblank); hrtimer_forward counts overruns.
 */
const char *
drm_linux_test_misc_hrtimer(void)
{
	struct hrtimer hrt;
	ktime_t before;
	int i;

	drm_linux_test_setup();

	/* Relative start: the expiry is now + delta.  */
	hrtimer_setup(&hrt, NULL, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
	before = ktime_get();
	hrtimer_start(&hrt, ms_to_ktime(500), HRTIMER_MODE_REL);
	CHECK(ktime_to_ms(ktime_sub(hrt.node.expires, before)) >= 500);
	CHECK(ktime_to_ms(ktime_sub(hrt.node.expires, before)) < 1500);
	hrtimer_cancel(&hrt);

	/* Forwarding: whole periods past now, counted.  */
	hrt.node.expires = ns_to_ktime(1000);
	CHECK(hrtimer_forward(&hrt, ns_to_ktime(3500), ns_to_ktime(1000)) == 3);
	CHECK(ktime_to_ns(hrt.node.expires) == 4000);
	CHECK(hrtimer_forward(&hrt, ns_to_ktime(3500), ns_to_ktime(1000)) == 0);

	/* Periodic: fires repeatedly, then stops.  */
	memset(&hrt_state, 0, sizeof(hrt_state));
	hrt_state.stop_after = 4;
	hrt_state.period = ms_to_ktime(10);
	hrtimer_setup(&hrt, hrt_periodic, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
	hrtimer_start(&hrt, hrt_state.period, HRTIMER_MODE_REL);
	for (i = 0; i < 300 && hrt_state.fired < 4; i++)
		kpause("hrtest", false, 1, NULL);
	CHECK(hrt_state.fired == 4);
	kpause("hrtest", false, MAX(2, hz / 10), NULL);
	CHECK(hrt_state.fired == 4);	/* stopped */
	hrtimer_cancel(&hrt);
	return NULL;
}

/*
 * Callbacks that take a while: begun says that one is running, ended
 * how many have finished.  With rearm they arm their timer again last.
 */
static struct {
	volatile unsigned	begun;
	volatile unsigned	ended;
	bool			rearm;
} slow_state;

#define	SLOW_US		100000

static enum hrtimer_restart
slow_hrtimer(struct hrtimer *hrt)
{

	slow_state.begun++;
	delay(SLOW_US);
	if (slow_state.rearm)
		hrtimer_forward_now(hrt, ms_to_ktime(2000));
	slow_state.ended++;
	return slow_state.rearm ? HRTIMER_RESTART : HRTIMER_NORESTART;
}

static void
slow_timer(struct timer_list *t)
{

	slow_state.begun++;
	delay(SLOW_US);
	if (slow_state.rearm)
		mod_timer(t, jiffies + 2 * hz);
	slow_state.ended++;
}

static bool
slow_wait_begun(unsigned n)
{
	int i;

	for (i = 0; i < 5 * hz && slow_state.begun < n; i++)
		kpause("slowtm", false, 1, NULL);
	return slow_state.begun >= n;
}

/*
 * hrtimer_cancel returns 1 exactly if an expiry was pending: i915 runs
 * the callback itself then, to drop the forcewake the timer held.
 */
const char *
drm_linux_test_misc_hrtimer_cancel(void)
{
	struct hrtimer hrt;

	drm_linux_test_setup();
	memset(&slow_state, 0, sizeof(slow_state));
	hrtimer_setup(&hrt, slow_hrtimer, CLOCK_MONOTONIC, HRTIMER_MODE_REL);

	CHECK(hrtimer_cancel(&hrt) == 0);		/* never started */
	hrtimer_start(&hrt, ms_to_ktime(5000), HRTIMER_MODE_REL);
	CHECK(hrtimer_cancel(&hrt) == 1);		/* pending */
	CHECK(!hrtimer_active(&hrt));
	CHECK(hrtimer_cancel(&hrt) == 0);
	hrtimer_start(&hrt, ms_to_ktime(5000), HRTIMER_MODE_REL);
	CHECK(hrtimer_try_to_cancel(&hrt) == 1);
	CHECK(hrtimer_try_to_cancel(&hrt) == 0);
	CHECK(slow_state.begun == 0);

	/* Running: wait; its work is done.  */
	hrtimer_start(&hrt, ms_to_ktime(1), HRTIMER_MODE_REL);
	CHECK(slow_wait_begun(1));
	CHECK(hrtimer_try_to_cancel(&hrt) == -1);
	CHECK(hrtimer_cancel(&hrt) == 0);
	CHECK(slow_state.ended == 1);

	/* Over long ago.  */
	hrtimer_start(&hrt, ms_to_ktime(1), HRTIMER_MODE_REL);
	CHECK(slow_wait_begun(2));
	kpause("slowtm", false, MAX(2, hz / 2), NULL);
	CHECK(slow_state.ended == 2);
	CHECK(hrtimer_try_to_cancel(&hrt) == 0);
	CHECK(hrtimer_cancel(&hrt) == 0);

	/* Running, and arms itself again: that expiry was pending.  */
	slow_state.rearm = true;
	hrtimer_start(&hrt, ms_to_ktime(1), HRTIMER_MODE_REL);
	CHECK(slow_wait_begun(3));
	CHECK(hrtimer_cancel(&hrt) == 1);
	CHECK(slow_state.ended == 3);
	CHECK(!hrtimer_active(&hrt));
	return NULL;
}

/* timer_delete_sync: when it returns, the callback is not running.  */
const char *
drm_linux_test_misc_timer_delete(void)
{
	struct timer_list t;

	drm_linux_test_setup();
	memset(&slow_state, 0, sizeof(slow_state));
	timer_setup(&t, slow_timer, 0);

	CHECK(timer_delete_sync(&t) == 0);
	CHECK(mod_timer(&t, jiffies + 5 * hz) == 0);
	CHECK(mod_timer(&t, jiffies + 5 * hz) == 1);
	CHECK(timer_delete_sync(&t) == 1);
	CHECK(timer_delete_sync(&t) == 0);

	mod_timer(&t, jiffies + 1);
	CHECK(slow_wait_begun(1));
	CHECK(timer_delete_sync(&t) == 0);
	CHECK(slow_state.ended == 1);

	slow_state.rearm = true;
	mod_timer(&t, jiffies + 1);
	CHECK(slow_wait_begun(2));
	CHECK(timer_delete_sync(&t) == 1);
	CHECK(slow_state.ended == 2);
	CHECK(!timer_pending(&t));
	return NULL;
}

static volatile unsigned tasklet_runs;

static void
count_tasklet(struct tasklet_struct *t)
{

	tasklet_runs++;
}

static bool
tasklet_wait_runs(unsigned n)
{
	int i;

	for (i = 0; i < 5 * hz && tasklet_runs < n; i++)
		kpause("tasklet", false, 1, NULL);
	return tasklet_runs == n;
}

/*
 * A tasklet scheduled while disabled.  The soft interrupt looks at it
 * now and then, which shows as the RUN bit; if it did nothing else, the
 * bit would be seen all the time, and a thread below it on the same CPU
 * would never run again.
 */
const char *
drm_linux_test_misc_tasklet_disabled(void)
{
	struct tasklet_struct t;
	unsigned i, seen = 0;

	drm_linux_test_setup();
	tasklet_setup(&t, count_tasklet);

	tasklet_disable(&t);
	tasklet_hi_schedule(&t);
	kpause("tasklet", false, 2, NULL);
	for (i = 0; i < 100000; i++) {
		if (test_bit(TASKLET_STATE_RUN, &t.state))
			seen++;
		delay(1);
	}
	CHECK(tasklet_runs == 0);
	CHECK(test_bit(TASKLET_STATE_SCHED, &t.state));
	tasklet_enable(&t);
	CHECK(tasklet_wait_runs(1));

	/* Enabled on the count, as i915 does, with and without a kick.  */
	atomic_inc(&t.count);
	tasklet_hi_schedule(&t);
	kpause("tasklet", false, 2, NULL);
	atomic_dec(&t.count);
	tasklet_hi_schedule(&t);
	CHECK(tasklet_wait_runs(2));
	atomic_inc(&t.count);
	tasklet_hi_schedule(&t);
	kpause("tasklet", false, 2, NULL);
	atomic_dec(&t.count);
	CHECK(tasklet_wait_runs(3));
	tasklet_kill(&t);
	CHECK(tasklet_runs == 3);

	CHECK(seen < 1000);
	return NULL;
}

static volatile bool tasklet_stop;

static void
again_tasklet(struct tasklet_struct *t)
{

	tasklet_runs++;
	if (!tasklet_stop)
		tasklet_hi_schedule(t);
}

/*
 * A tasklet that schedules itself again each time: it goes on, but not
 * without pause, or nothing else would run on that CPU.
 */
const char *
drm_linux_test_misc_tasklet_again(void)
{
	struct tasklet_struct t;
	int start, ticks;
	unsigned runs;

	drm_linux_test_setup();
	tasklet_setup(&t, again_tasklet);
	start = getticks();
	tasklet_hi_schedule(&t);
	kpause("tasklet", false, 10, NULL);
	runs = tasklet_runs;
	ticks = getticks() - start;
	tasklet_stop = true;
	kpause("tasklet", false, 3, NULL);
	tasklet_kill(&t);
	CHECK(runs > 1);
	/* linux_tasklet.c: at most 1000 rounds each tick. */
	CHECK(runs <= (unsigned)(ticks + 1) * 1000);
	return NULL;
}

/* Walks as i915's lut_close, which leaves some entries in place.  */
const char *
drm_linux_test_misc_radix_walk(void)
{
	static const unsigned long keys[] = { 0, 1, 2, 7, 100000, ULONG_MAX };
	struct radix_tree_root root;
	struct radix_tree_iter iter;
	void **slot;
	unsigned n;

	drm_linux_test_setup();
	INIT_RADIX_TREE(&root, GFP_KERNEL);
	for (n = 0; n < __arraycount(keys); n++)
		CHECK(radix_tree_insert(&root, keys[n],
		    xa_mk_value(keys[n] & 0xffff)) == 0);

	n = 0;
	radix_tree_for_each_slot(slot, &root, &iter, 0) {
		CHECK(n < __arraycount(keys));
		CHECK(iter.index == keys[n]);
		CHECK(*slot == xa_mk_value(keys[n] & 0xffff));
		n++;
	}
	CHECK(n == __arraycount(keys));

	/* Delete every other entry on the way.  */
	n = 0;
	rcu_read_lock();
	radix_tree_for_each_slot(slot, &root, &iter, 0) {
		CHECK(n < __arraycount(keys));
		CHECK(iter.index == keys[n]);
		if (n++ % 2)
			radix_tree_iter_delete(&root, &iter, slot);
	}
	rcu_read_unlock();
	CHECK(n == __arraycount(keys));
	CHECK(radix_tree_lookup(&root, 1) == NULL);
	CHECK(radix_tree_lookup(&root, 2) == xa_mk_value(2));

	CHECK(radix_tree_insert(&root, 2, &root) == -EEXIST);
	CHECK(radix_tree_lookup(&root, 2) == xa_mk_value(2));

	radix_tree_for_each_slot(slot, &root, &iter, 0)
		radix_tree_delete(&root, iter.index);
	CHECK(radix_tree_empty(&root));
	rcu_barrier();
	return NULL;
}

/*
 * A list of five entries (1, 2, 1, 3, 1 pages) whose mapping merged
 * them into two DMA entries (5 and 3 pages), as bus_dma does with
 * neighbours: the DMA walks must see exactly the eight mapped pages, at
 * the DMA addresses, and the walks of the pages exactly the eight
 * pages, or those of the entries asked for.
 */
#define	DMA_AT(i)	((dma_addr_t)dma_pg[i] * PAGE_SIZE)

const char *
drm_linux_test_misc_sg_iter(void)
{
	static const unsigned int pages[5] = { 1, 2, 1, 3, 1 };
	/* DMA addresses in pages: PAGE_SIZE may be a run-time value. */
	static const unsigned int dma_pg[8] = {
		0x100, 0x101, 0x102, 0x103, 0x104,
		0x400, 0x401, 0x402,
	};
	struct scatterlist sgl[5], *sg;
	struct sg_table sgt = { .sgl = sgl, .nents = 2, .orig_nents = 5 };
	struct sg_dma_page_iter dma_iter;
	struct sg_page_iter iter;
	unsigned int i, n;

	sg_init_table(sgl, 5);
	for_each_sg(sgl, sg, 5, i) {
		sg->offset = 0;
		sg->length = pages[i] * PAGE_SIZE;
		sg_dma_address(sg) = 0;
		sg_dma_len(sg) = 0;
	}
	sg_dma_address(&sgl[0]) = DMA_AT(0);
	sg_dma_len(&sgl[0]) = 5 * PAGE_SIZE;
	sg_dma_address(&sgl[1]) = DMA_AT(5);
	sg_dma_len(&sgl[1]) = 3 * PAGE_SIZE;

	CHECK(sg_page_count(&sgl[1]) == 2);
	CHECK(sg_dma_page_count(&sgl[1]) == 3);
	CHECK(sg_dma_page_count(&sgl[2]) == 0);

	/* The DMA pages of the table, with the loop macro.  */
	n = 0;
	for_each_sgtable_dma_page(&sgt, &dma_iter, 0) {
		CHECK(n < 8);
		CHECK(sg_page_iter_dma_address(&dma_iter) == DMA_AT(n));
		n++;
	}
	CHECK(n == 8);

	/* The same with the step function drivers call themselves.  */
	n = 0;
	__sg_page_iter_start(&dma_iter.base, sgl, sgt.nents, 0);
	while (__sg_page_iter_dma_next(&dma_iter)) {
		CHECK(n < 8);
		CHECK(sg_page_iter_dma_address(&dma_iter) == DMA_AT(n));
		n++;
	}
	CHECK(n == 8);

	/* The pages of the table: all five entries, by their own sizes.  */
	n = 0;
	for_each_sgtable_page(&sgt, &iter, 0)
		n++;
	CHECK(n == 8);
	n = 0;
	__sg_page_iter_start(&iter, sgl, sgt.orig_nents, 0);
	while (__sg_page_iter_next(&iter))
		n++;
	CHECK(n == 8);

	/* A walk of the first two entries stops though the list goes on.  */
	n = 0;
	for_each_sg_page(sgl, &iter, 2, 0) {
		CHECK(iter.sg == &sgl[0] || iter.sg == &sgl[1]);
		n++;
	}
	CHECK(n == 3);

	/* Starting at a page offset, across the first DMA entry's end.  */
	n = 0;
	for_each_sgtable_dma_page(&sgt, &dma_iter, 4) {
		CHECK(n < 4);
		CHECK(sg_page_iter_dma_address(&dma_iter) == DMA_AT(4 + n));
		n++;
	}
	CHECK(n == 4);

	/* A mapped entry that does not start on a page boundary.  */
	sg_dma_address(&sgl[1]) = 0x400800;
	sg_dma_len(&sgl[1]) = PAGE_SIZE;
	CHECK(sg_dma_page_count(&sgl[1]) == 2);
	return NULL;
}

/*
 * disable_work_sync, disable_delayed_work_sync: from the return to the
 * matching enable the work item is refused, is not pending and does
 * not run, also while other threads keep queueing it; the disables
 * nest.
 */
static struct {
	struct workqueue_struct	*wq;
	struct work_struct	work;
	struct delayed_work	dwork;
	volatile unsigned	sealed;		/* work must not run */
	volatile unsigned	dsealed;	/* dwork must not run */
	volatile unsigned	ran, dran;
	volatile unsigned	bad;		/* ran while sealed */
	volatile unsigned	stop;
	struct delayed_work	again;
	struct delayed_work	slow;
	volatile unsigned	sran;
	struct rcu_work		rwork;
	struct rcu_head		rhead;
	volatile unsigned	rran;
	volatile unsigned	inside;		/* wd_again is running */
} wd;

static void
wd_work(struct work_struct *work)
{

	atomic_inc_uint(&wd.ran);
	if (atomic_load_relaxed(&wd.sealed))
		atomic_inc_uint(&wd.bad);
}

static void
wd_dwork(struct work_struct *work)
{

	atomic_inc_uint(&wd.dran);
	if (atomic_load_relaxed(&wd.dsealed))
		atomic_inc_uint(&wd.bad);
}

/*
 * Keeps the callbacks behind it waiting: those handed over once this
 * one has been taken up.
 */
static void
wd_rcu_slow(struct rcu_head *head)
{

	kpause("wdtestr", false, MAX(2, hz / 5), NULL);
}

static void
wd_rcu(struct work_struct *work)
{

	atomic_inc_uint(&wd.rran);
}

/* Takes a while before it has done its work.  */
static void
wd_slow(struct work_struct *work)
{

	kpause("wdtests", false, MAX(2, hz / 5), NULL);
	atomic_inc_uint(&wd.sran);
}

/* Puts itself back with a delay and then is busy for a while.  */
static void
wd_again(struct work_struct *work)
{

	atomic_store_relaxed(&wd.inside, 1);
	(void)queue_delayed_work(wd.wq, &wd.again, 10 * hz);
	kpause("wdtesta", false, MAX(2, hz / 5), NULL);
	atomic_store_relaxed(&wd.inside, 0);
}

static void
wd_queuer(void *cookie)
{
	unsigned n = 0;

	while (!atomic_load_relaxed(&wd.stop)) {
		queue_work(wd.wq, &wd.work);
		if (n & 1)
			queue_delayed_work(wd.wq, &wd.dwork, 0);
		else
			mod_delayed_work(wd.wq, &wd.dwork, 0);
		/* A rump kernel does not preempt: let the others run.  */
		if ((++n & 0x3f) == 0)
			kpause("wdtestq", false, 1, NULL);
	}
	kthread_exit(0);
}

const char *
drm_linux_test_misc_work_disable(void)
{
	struct lwp *l[4];
	unsigned i, ran;
	bool c;

	drm_linux_test_setup();

	memset(&wd, 0, sizeof(wd));
	wd.wq = alloc_ordered_workqueue("wdtest", 0);
	CHECK(wd.wq != NULL);
	INIT_WORK(&wd.work, wd_work);
	INIT_DELAYED_WORK(&wd.dwork, wd_dwork);

	/* A work item that was never queued: disabled, it is refused.  */
	CHECK(!disable_work_sync(&wd.work));
	CHECK(!queue_work(wd.wq, &wd.work));
	CHECK(!work_pending(&wd.work));
	CHECK(!disable_work_sync(&wd.work));	/* disables nest */
	CHECK(!enable_work(&wd.work));
	CHECK(!queue_work(wd.wq, &wd.work));
	CHECK(enable_work(&wd.work));
	CHECK(queue_work(wd.wq, &wd.work));
	flush_work(&wd.work);
	CHECK(wd.ran == 1);

	CHECK(!disable_delayed_work_sync(&wd.dwork));
	CHECK(!queue_delayed_work(wd.wq, &wd.dwork, 0));
	CHECK(!mod_delayed_work(wd.wq, &wd.dwork, 0));
	CHECK(!delayed_work_pending(&wd.dwork));
	CHECK(enable_delayed_work(&wd.dwork));
	CHECK(queue_delayed_work(wd.wq, &wd.dwork, 0));
	flush_delayed_work(&wd.dwork);
	CHECK(wd.dran == 1);

	/* Disabling takes a pending work item off: it does not run.  */
	ran = wd.dran;
	CHECK(queue_delayed_work(wd.wq, &wd.dwork, 10 * hz));
	CHECK(disable_delayed_work_sync(&wd.dwork));
	CHECK(!delayed_work_pending(&wd.dwork));
	CHECK(enable_delayed_work(&wd.dwork));
	CHECK(wd.dran == ran);

	/*
	 * Flushing a delayed work item that is waiting for its delay
	 * runs it now and returns when it has run.
	 */
	INIT_DELAYED_WORK(&wd.slow, wd_slow);
	CHECK(queue_delayed_work(wd.wq, &wd.slow, 10 * hz));
	CHECK(flush_delayed_work(&wd.slow));
	CHECK(wd.sran == 1);
	CHECK(!delayed_work_pending(&wd.slow));

	/*
	 * Work waiting for an RCU grace period: a cancel that waits
	 * returns with it neither waiting, queued nor running (true
	 * unless it had run already), and it can be queued again.
	 */
	INIT_RCU_WORK(&wd.rwork, wd_rcu);
	call_rcu(&wd.rhead, wd_rcu_slow);
	kpause("wdtest", false, MAX(1, hz / 20), NULL);
	queue_rcu_work(wd.wq, &wd.rwork);
	c = cancel_work_sync(&wd.rwork.work);
	ran = wd.rran;
	CHECK(c);
	CHECK(ran == 0);
	CHECK(!work_pending(&wd.rwork.work));
	rcu_barrier();
	flush_workqueue(wd.wq);
	CHECK(wd.rran == ran);

	/* The queue's lists are whole: other work still runs.  */
	i = wd.ran;
	CHECK(queue_work(wd.wq, &wd.work));
	flush_workqueue(wd.wq);
	CHECK(wd.ran == i + 1);

	queue_rcu_work(wd.wq, &wd.rwork);
	rcu_barrier();
	flush_workqueue(wd.wq);
	CHECK(wd.rran == ran + 1);

	/* Disabled while it waits: its callback drops it.  */
	ran = wd.rran;
	call_rcu(&wd.rhead, wd_rcu_slow);
	kpause("wdtest", false, MAX(1, hz / 20), NULL);
	queue_rcu_work(wd.wq, &wd.rwork);
	CHECK(!disable_work(&wd.rwork.work));
	rcu_barrier();
	flush_workqueue(wd.wq);
	CHECK(wd.rran == ran);
	CHECK(!work_pending(&wd.rwork.work));
	queue_rcu_work(wd.wq, &wd.rwork);
	rcu_barrier();
	flush_workqueue(wd.wq);
	CHECK(wd.rran == ran);
	CHECK(!work_pending(&wd.rwork.work));
	(void)enable_work(&wd.rwork.work);

	/*
	 * A work item that is running and has scheduled itself again:
	 * the cancel takes back the new schedule and still waits for
	 * the run in progress.
	 */
	INIT_DELAYED_WORK(&wd.again, wd_again);
	CHECK(queue_delayed_work(wd.wq, &wd.again, 0));
	for (i = 0; i < 500 && !(atomic_load_relaxed(&wd.inside) &&
	    delayed_work_pending(&wd.again)); i++)
		kpause("wdtest", false, 1, NULL);
	CHECK(atomic_load_relaxed(&wd.inside));
	CHECK(delayed_work_pending(&wd.again));
	CHECK(cancel_delayed_work_sync(&wd.again));
	CHECK(!atomic_load_relaxed(&wd.inside));
	CHECK(!delayed_work_pending(&wd.again));

	/* Against threads that queue all the time.  */
	for (i = 0; i < __arraycount(l); i++)
		CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN,
		    NULL, wd_queuer, NULL, &l[i], "wdtestq%u", i) == 0);
	for (i = 0; i < 400; i++) {
		(void)disable_work_sync(&wd.work);
		atomic_store_relaxed(&wd.sealed, 1);
		(void)disable_delayed_work_sync(&wd.dwork);
		atomic_store_relaxed(&wd.dsealed, 1);
		/* Time for a work item queued in spite of it to run.  */
		kpause("wdtest", false, 1, NULL);
		atomic_store_relaxed(&wd.dsealed, 0);
		(void)enable_delayed_work(&wd.dwork);
		atomic_store_relaxed(&wd.sealed, 0);
		(void)enable_work(&wd.work);
		if ((i & 7) == 0)
			kpause("wdtest", false, 1, NULL);
	}
	atomic_store_relaxed(&wd.stop, 1);
	for (i = 0; i < __arraycount(l); i++)
		CHECK(kthread_join(l[i]) == 0);
	(void)cancel_work_sync(&wd.work);
	(void)cancel_delayed_work_sync(&wd.dwork);
	destroy_workqueue(wd.wq);

	CHECK(wd.ran > 1);		/* the queuers got through */
	CHECK(wd.dran > 1);
	CHECK(wd.bad == 0);
	return NULL;
}

/*
 * A wound/wait mutex locked with acquire contexts and without at the
 * same time.  Every wait is bounded here, so a thread left sleeping
 * shows as a failed check, not as a test that hangs.
 */
static DEFINE_WW_CLASS(wwt_class);

static struct {
	struct ww_mutex		m;
	volatile unsigned	stage;	/* of the context thread */
	volatile unsigned	go;
	volatile int		ret;
	volatile unsigned	plain;	/* locks taken without a context */
	volatile unsigned	seen;	/* of those, when the waiter got it */
} wwt;

static bool
wwt_until(volatile unsigned *v, unsigned want)	/* v only grows */
{
	unsigned i;

	for (i = 0; i < 2 * hz && atomic_load_relaxed(v) < want; i++)
		kpause("wwtest", false, 1, NULL);
	return atomic_load_relaxed(v) >= want;
}

/* Lock without a context, once.  */
static void
wwt_plain(void *arg)
{

	(void)ww_mutex_lock(&wwt.m, NULL);
	atomic_inc_uint(&wwt.plain);
	ww_mutex_unlock(&wwt.m);
	kthread_exit(0);
}

/* An older context that waits for the mutex.  */
static void
wwt_waiter(void *arg)
{
	struct ww_acquire_ctx ctx;

	ww_acquire_init(&ctx, &wwt_class);
	atomic_store_relaxed(&wwt.stage, 1);
	(void)wwt_until(&wwt.go, 1);
	wwt.ret = ww_mutex_lock(&wwt.m, &ctx);
	wwt.seen = atomic_load_relaxed(&wwt.plain);
	atomic_store_relaxed(&wwt.stage, 2);
	if (wwt.ret == 0)
		ww_mutex_unlock(&wwt.m);
	ww_acquire_fini(&ctx);
	kthread_exit(0);
}

/* A context that holds the mutex and locks it again when told.  */
static void
wwt_owner(void *arg)
{
	struct ww_acquire_ctx ctx;
	bool again = (arg == &wwt);	/* a null arg arrives as the lwp */

	ww_acquire_init(&ctx, &wwt_class);
	(void)ww_mutex_lock(&wwt.m, &ctx);
	atomic_store_relaxed(&wwt.stage, 1);
	(void)wwt_until(&wwt.go, 1);
	if (again)
		wwt.ret = ww_mutex_lock(&wwt.m, &ctx);
	atomic_store_relaxed(&wwt.stage, 2);
	(void)wwt_until(&wwt.go, 2);
	ww_mutex_unlock(&wwt.m);
	ww_acquire_fini(&ctx);
	kthread_exit(0);
}

/*
 * Three contexts and two mutexes: the oldest and the middle one wait
 * for a mutex the youngest holds, and the middle one holds the mutex
 * the oldest wants next.
 */
static struct {
	struct ww_mutex		m1, m2;
	volatile unsigned	old, mid, young, go;
	volatile int		oldret, midret;
} wwc;

static void
wwc_old(void *arg)
{
	struct ww_acquire_ctx ctx;

	ww_acquire_init(&ctx, &wwt_class);
	atomic_store_relaxed(&wwc.old, 1);
	(void)wwt_until(&wwc.go, 2);
	(void)ww_mutex_lock(&wwc.m1, &ctx);	/* waits for the youngest */
	wwc.oldret = ww_mutex_lock(&wwc.m2, &ctx);
	atomic_store_relaxed(&wwc.old, 2);
	if (wwc.oldret == 0)
		ww_mutex_unlock(&wwc.m2);
	ww_mutex_unlock(&wwc.m1);
	ww_acquire_fini(&ctx);
	kthread_exit(0);
}

static void
wwc_mid(void *arg)
{
	struct ww_acquire_ctx ctx;

	ww_acquire_init(&ctx, &wwt_class);
	(void)ww_mutex_lock(&wwc.m2, &ctx);
	atomic_store_relaxed(&wwc.mid, 1);
	(void)wwt_until(&wwc.go, 1);
	wwc.midret = ww_mutex_lock(&wwc.m1, &ctx);	/* waits likewise */
	atomic_store_relaxed(&wwc.mid, 2);
	if (wwc.midret == 0)
		ww_mutex_unlock(&wwc.m1);
	ww_mutex_unlock(&wwc.m2);
	ww_acquire_fini(&ctx);
	kthread_exit(0);
}

static void
wwc_young(void *arg)
{
	struct ww_acquire_ctx ctx;

	ww_acquire_init(&ctx, &wwt_class);
	(void)ww_mutex_lock(&wwc.m1, &ctx);
	atomic_store_relaxed(&wwc.young, 1);
	(void)wwt_until(&wwc.go, 3);
	ww_mutex_unlock(&wwc.m1);
	ww_acquire_fini(&ctx);
	kthread_exit(0);
}

const char *
drm_linux_test_misc_ww_mutex(void)
{
	struct ww_acquire_ctx ctx;
	struct lwp *lc, *lp, *lo;
	int ret;

	drm_linux_test_setup();

	/*
	 * 1. A waiting context gets the mutex although a thread without
	 *    a context came in between: the owner's unlock then hands
	 *    the mutex to nobody, and neither does the other's.
	 */
	memset(&wwt, 0, sizeof(wwt));
	ww_mutex_init(&wwt.m, &wwt_class);
	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN, NULL,
	    wwt_waiter, NULL, &lc, "wwtestc") == 0);
	CHECK(wwt_until(&wwt.stage, 1));	/* its context is the older */
	ww_acquire_init(&ctx, &wwt_class);
	CHECK(ww_mutex_lock(&wwt.m, &ctx) == 0);
	atomic_store_relaxed(&wwt.go, 1);
	kpause("wwtest", false, hz/10, NULL);	/* it waits in the tree */
	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN, NULL,
	    wwt_plain, NULL, &lp, "wwtestp") == 0);
	kpause("wwtest", false, hz/10, NULL);	/* and this one, without */
	ww_mutex_unlock(&wwt.m);
	ww_acquire_fini(&ctx);
	CHECK(wwt_until(&wwt.plain, 1));
	CHECK(wwt_until(&wwt.stage, 2));	/* not asleep on a free mutex */
	CHECK(wwt.ret == 0);
	CHECK(wwt.seen == 1);	/* after a context, the one without */
	(void)kthread_join(lc);
	(void)kthread_join(lp);
	CHECK(!ww_mutex_is_locked(&wwt.m));
	ww_mutex_destroy(&wwt.m);

	/*
	 * 2. The owner locks its mutex again while a thread without a
	 *    context waits for it: -EALREADY, not a wait for itself.
	 */
	memset(&wwt, 0, sizeof(wwt));
	ww_mutex_init(&wwt.m, &wwt_class);
	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN, NULL,
	    wwt_owner, &wwt, &lc, "wwtesto") == 0);
	CHECK(wwt_until(&wwt.stage, 1));
	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN, NULL,
	    wwt_plain, NULL, &lp, "wwtestp") == 0);
	kpause("wwtest", false, hz/10, NULL);
	atomic_store_relaxed(&wwt.go, 1);
	CHECK(wwt_until(&wwt.stage, 2));
	CHECK(wwt.ret == -EALREADY);
	atomic_store_relaxed(&wwt.go, 2);
	(void)kthread_join(lc);
	(void)kthread_join(lp);
	CHECK(wwt.plain == 1);
	ww_mutex_destroy(&wwt.m);

	/*
	 * 3. A younger context is told to back off from a mutex an
	 *    older one holds, also while a thread without a context
	 *    waits for it.
	 */
	memset(&wwt, 0, sizeof(wwt));
	ww_mutex_init(&wwt.m, &wwt_class);
	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN, NULL,
	    wwt_owner, NULL, &lc, "wwtesto") == 0);
	CHECK(wwt_until(&wwt.stage, 1));
	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN, NULL,
	    wwt_plain, NULL, &lp, "wwtestp") == 0);
	kpause("wwtest", false, hz/10, NULL);
	atomic_store_relaxed(&wwt.go, 1);
	ww_acquire_init(&ctx, &wwt_class);
	/* Were it to wait, the owner lets go in the end.  */
	ret = ww_mutex_lock(&wwt.m, &ctx);
	if (ret == 0)
		ww_mutex_unlock(&wwt.m);
	ww_acquire_fini(&ctx);
	atomic_store_relaxed(&wwt.go, 2);
	(void)kthread_join(lc);
	(void)kthread_join(lp);
	CHECK(ret == -EDEADLK);
	CHECK(wwt.plain == 1);
	ww_mutex_destroy(&wwt.m);

	/*
	 * 4. A context waiting for a mutex backs off when the mutex
	 *    comes to an older context and it holds another: the older
	 *    one may want that next, and would wait for it for good.
	 */
	memset(&wwc, 0, sizeof(wwc));
	ww_mutex_init(&wwc.m1, &wwt_class);
	ww_mutex_init(&wwc.m2, &wwt_class);
	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN, NULL,
	    wwc_old, NULL, &lo, "wwtest1") == 0);
	CHECK(wwt_until(&wwc.old, 1));
	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN, NULL,
	    wwc_mid, NULL, &lc, "wwtest2") == 0);
	CHECK(wwt_until(&wwc.mid, 1));
	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN, NULL,
	    wwc_young, NULL, &lp, "wwtest3") == 0);
	CHECK(wwt_until(&wwc.young, 1));
	atomic_store_relaxed(&wwc.go, 1);
	kpause("wwtest", false, hz/10, NULL);	/* the middle one waits */
	atomic_store_relaxed(&wwc.go, 2);
	kpause("wwtest", false, hz/10, NULL);	/* and the oldest */
	atomic_store_relaxed(&wwc.go, 3);	/* the youngest unlocks */
	CHECK(wwt_until(&wwc.mid, 2));
	CHECK(wwc.midret == -EDEADLK);
	CHECK(wwt_until(&wwc.old, 2));
	CHECK(wwc.oldret == 0);
	(void)kthread_join(lo);
	(void)kthread_join(lc);
	(void)kthread_join(lp);
	ww_mutex_destroy(&wwc.m1);
	ww_mutex_destroy(&wwc.m2);

	return NULL;
}

/*
 * Division: to nearest with zero, unsigned and negative operands, and
 * of numbers with the top bit set.
 */
const char *
drm_linux_test_misc_div(void)
{
	volatile unsigned u0 = 0, u7 = 7, big = 0xffff;
	volatile int m7 = -7, p7 = 7, m2 = -2, p2 = 2, p3 = 3, z = 0;
	volatile uint64_t top = 0xfffffffffffffff0ULL;

	CHECK(DIV_ROUND_CLOSEST(u0, big) == 0);
	CHECK(DIV_ROUND_CLOSEST(u0, 255) == 0);
	CHECK(DIV_ROUND_CLOSEST(u7, 2) == 4);
	CHECK(DIV_ROUND_CLOSEST(z, p3) == 0);
	CHECK(DIV_ROUND_CLOSEST(p7, p3) == 2);
	CHECK(DIV_ROUND_CLOSEST(p7, p2) == 4);
	CHECK(DIV_ROUND_CLOSEST(m7, p2) == -4);
	CHECK(DIV_ROUND_CLOSEST(p7, m2) == -4);
	CHECK(DIV_ROUND_CLOSEST(m7, m2) == 4);
	CHECK(DIV_ROUND_CLOSEST(m7, p3) == -2);

	CHECK(div64_u64(top, 16) == 0x0fffffffffffffffULL);
	CHECK(div64_u64(top, top) == 1);
	CHECK(div_u64(top, 16) == 0x0fffffffffffffffULL);
	CHECK(mul_u64_u32_div(top, 3, 6) == 0x7ffffffffffffff8ULL);
	CHECK(mul_u64_u32_div(1000, 7, 13) == 538);
	return NULL;
}
