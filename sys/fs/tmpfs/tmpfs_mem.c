/*	$NetBSD: tmpfs_mem.c,v 1.15 2026/10/07 04:25:08 kre Exp $	*/

/*
 * Copyright (c) 2010, 2011, 2020 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Mindaugas Rasiukevicius.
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

/*
 * tmpfs memory allocation routines.
 * Implements memory usage accounting and limiting.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: tmpfs_mem.c,v 1.15 2026/10/07 04:25:08 kre Exp $");

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/cpu.h>
#include <sys/kmem.h>
#include <sys/namei.h>
#include <sys/pool.h>

#include <fs/tmpfs/tmpfs.h>

extern pool_cache_t	tmpfs_dirent_cache;
extern pool_cache_t	tmpfs_node_cache;

/*
 * Every file, name and directory entry counts against the limit of the
 * mount.  For many threads that make and remove files that one number would
 * be all they wait for, so each CPU has some credit: bytes that are in
 * tm_bytes_used already, but not in any file.
 *
 * A request is served from the credit of the CPU.  When that is not enough
 * it goes to the mount, and takes TMPFS_CREDIT more if there's plenty.  What
 * is given back becomes credit, up to twice as much.  Before a request is
 * refused all credit goes back, with the locks of all CPUs held at once, so
 * the limit is as exact as without: see tests/models/vfs/TmpfsCredit.tla.
 *
 * Lock order: tc_lock of the CPUs, in the order of the array; tm_acc_lock.
 */
#define	TMPFS_CREDIT	(32 * 1024)

struct tmpfs_credit {
	kmutex_t	tc_lock;
	size_t		tc_bytes;
} __aligned(COHERENCY_UNIT);

void
tmpfs_mntmem_init(struct tmpfs_mount *mp, uint64_t memlimit)
{
	u_int i;

	mutex_init(&mp->tm_acc_lock, MUTEX_DEFAULT, IPL_NONE);
	mp->tm_mem_limit = memlimit;
	mp->tm_bytes_used = 0;

	mp->tm_ncredit = MAX(ncpu, 1);
	mp->tm_creditmem = kmem_zalloc((mp->tm_ncredit + 1) *
	    sizeof(struct tmpfs_credit), KM_SLEEP);
	mp->tm_credit = (struct tmpfs_credit *)roundup2(
	    (uintptr_t)mp->tm_creditmem, COHERENCY_UNIT);
	for (i = 0; i < mp->tm_ncredit; i++)
		mutex_init(&mp->tm_credit[i].tc_lock, MUTEX_DEFAULT, IPL_NONE);
}

void
tmpfs_mntmem_destroy(struct tmpfs_mount *mp)
{
	u_int i;

	tmpfs_mem_settle(mp);
	KASSERT(mp->tm_bytes_used == 0);
	tmpfs_mem_unsettle(mp);

	for (i = 0; i < mp->tm_ncredit; i++)
		mutex_destroy(&mp->tm_credit[i].tc_lock);
	kmem_free(mp->tm_creditmem, (mp->tm_ncredit + 1) *
	    sizeof(struct tmpfs_credit));
	mutex_destroy(&mp->tm_acc_lock);
}

/*
 * tmpfs_mem_settle: take all credit back, so that tm_bytes_used is what the
 * files have.  It stays so until tmpfs_mem_unsettle().
 */
void
tmpfs_mem_settle(struct tmpfs_mount *mp)
{
	size_t bytes = 0;
	u_int i;

	for (i = 0; i < mp->tm_ncredit; i++) {
		mutex_enter(&mp->tm_credit[i].tc_lock);
		bytes += mp->tm_credit[i].tc_bytes;
		mp->tm_credit[i].tc_bytes = 0;
	}
	mutex_enter(&mp->tm_acc_lock);
	KASSERT(mp->tm_bytes_used >= bytes);
	mp->tm_bytes_used -= bytes;
}

void
tmpfs_mem_unsettle(struct tmpfs_mount *mp)
{
	u_int i;

	mutex_exit(&mp->tm_acc_lock);
	for (i = mp->tm_ncredit; i-- > 0;)
		mutex_exit(&mp->tm_credit[i].tc_lock);
}

int
tmpfs_mntmem_set(struct tmpfs_mount *mp, uint64_t memlimit)
{
	int error;

	tmpfs_mem_settle(mp);
	if (round_page(mp->tm_bytes_used) >= memlimit)
		error = EBUSY;
	else {
		error = 0;
		mp->tm_mem_limit = memlimit;
	}
	tmpfs_mem_unsettle(mp);
	return error;
}

/*
 * tmpfs_mem_info: return the number of available memory pages.
 *
 * => If 'total' is true, then return _total_ amount of pages.
 * => If false, then return the amount of _free_ memory pages.
 *
 * Remember to remove uvmexp.freetarg from the returned value to avoid
 * excessive memory usage.
 */
size_t
tmpfs_mem_info(bool total)
{
	size_t size = 0;

	size += uvmexp.swpgavail;
	if (!total) {
		size -= uvmexp.swpgonly;
	}
	size += uvm_availmem(true);
	size += uvmexp.filepages;
	if (size > uvmexp.wired) {
		size -= uvmexp.wired;
	} else {
		size = 0;
	}
	return size;
}

uint64_t
tmpfs_bytes_max(struct tmpfs_mount *mp)
{
	psize_t freepages = tmpfs_mem_info(false);
	int freetarg = uvmexp.freetarg;	// XXX unlocked
	uint64_t avail_mem;

	if (freepages < freetarg) {
		freepages = 0;
	} else {
		freepages -= freetarg;
	}
	avail_mem = round_page(mp->tm_bytes_used) +
		((uint64_t)freepages << PAGE_SHIFT);
	return MIN(mp->tm_mem_limit, avail_mem);
}

size_t
tmpfs_pages_avail(struct tmpfs_mount *mp)
{

	return (tmpfs_bytes_max(mp) - mp->tm_bytes_used) >> PAGE_SHIFT;
}

/* The credit of this CPU, or of the one it was on a moment ago: no matter. */
static inline struct tmpfs_credit *
tmpfs_mem_credit(struct tmpfs_mount *mp)
{

	return &mp->tm_credit[cpu_index(curcpu()) % mp->tm_ncredit];
}

bool
tmpfs_mem_incr(struct tmpfs_mount *mp, size_t sz)
{
	struct tmpfs_credit *tc = tmpfs_mem_credit(mp);
	uint64_t lim;
	size_t more;
	bool ok;

	mutex_enter(&tc->tc_lock);
	if (__predict_true(tc->tc_bytes >= sz)) {
		tc->tc_bytes -= sz;
		mutex_exit(&tc->tc_lock);
		return true;
	}

	mutex_enter(&mp->tm_acc_lock);
	lim = tmpfs_bytes_max(mp);
	ok = mp->tm_bytes_used + sz < lim;
	if (ok) {
		more = TMPFS_CREDIT;
		if (mp->tm_bytes_used + sz +
		    (uint64_t)2 * TMPFS_CREDIT * mp->tm_ncredit >= lim)
			more = 0;
		mp->tm_bytes_used += sz + more;
		tc->tc_bytes += more;
	}
	mutex_exit(&mp->tm_acc_lock);
	mutex_exit(&tc->tc_lock);
	if (__predict_true(ok))
		return true;

	/* Maybe the other CPUs have what is missing. */
	tmpfs_mem_settle(mp);
	ok = mp->tm_bytes_used + sz < tmpfs_bytes_max(mp);
	if (ok)
		mp->tm_bytes_used += sz;
	tmpfs_mem_unsettle(mp);
	return ok;
}

void
tmpfs_mem_decr(struct tmpfs_mount *mp, size_t sz)
{
	struct tmpfs_credit *tc = tmpfs_mem_credit(mp);
	size_t back;

	mutex_enter(&tc->tc_lock);
	tc->tc_bytes += sz;
	if (__predict_false(tc->tc_bytes > 2 * TMPFS_CREDIT)) {
		back = tc->tc_bytes - TMPFS_CREDIT;
		tc->tc_bytes -= back;
		mutex_enter(&mp->tm_acc_lock);
		KASSERT(mp->tm_bytes_used >= back);
		mp->tm_bytes_used -= back;
		mutex_exit(&mp->tm_acc_lock);
	}
	mutex_exit(&tc->tc_lock);
}

struct tmpfs_dirent *
tmpfs_dirent_get(struct tmpfs_mount *mp)
{

	if (!tmpfs_mem_incr(mp, sizeof(struct tmpfs_dirent))) {
		return NULL;
	}
	return pool_cache_get(tmpfs_dirent_cache, PR_WAITOK);
}

void
tmpfs_dirent_put(struct tmpfs_mount *mp, struct tmpfs_dirent *de)
{

	tmpfs_mem_decr(mp, sizeof(struct tmpfs_dirent));
	pool_cache_put(tmpfs_dirent_cache, de);
}

struct tmpfs_node *
tmpfs_node_get(struct tmpfs_mount *mp)
{

	if (atomic_inc_uint_nv(&mp->tm_nodes_cnt) >= mp->tm_nodes_max) {
		atomic_dec_uint(&mp->tm_nodes_cnt);
		return NULL;
	}
	if (!tmpfs_mem_incr(mp, sizeof(struct tmpfs_node))) {
		atomic_dec_uint(&mp->tm_nodes_cnt);
		return NULL;
	}
	return pool_cache_get(tmpfs_node_cache, PR_WAITOK);
}

void
tmpfs_node_put(struct tmpfs_mount *mp, struct tmpfs_node *tn)
{

	atomic_dec_uint(&mp->tm_nodes_cnt);
	tmpfs_mem_decr(mp, sizeof(struct tmpfs_node));
	pool_cache_put(tmpfs_node_cache, tn);
}

/*
 * Quantum size to round-up the tmpfs names in order to reduce re-allocations.
 */

#define	TMPFS_NAME_QUANTUM	(32)

char *
tmpfs_strname_alloc(struct tmpfs_mount *mp, size_t len)
{
	const size_t sz = roundup2(len, TMPFS_NAME_QUANTUM);

	KASSERT(sz > 0 && sz <= 1024);
	if (!tmpfs_mem_incr(mp, sz)) {
		return NULL;
	}
	return kmem_alloc(sz, KM_SLEEP);
}

void
tmpfs_strname_free(struct tmpfs_mount *mp, char *str, size_t len)
{
	const size_t sz = roundup2(len, TMPFS_NAME_QUANTUM);

	KASSERT(sz > 0 && sz <= 1024);
	tmpfs_mem_decr(mp, sz);
	kmem_free(str, sz);
}

bool
tmpfs_strname_neqlen(struct componentname *fcnp, struct componentname *tcnp)
{
	const size_t fln = fcnp->cn_namelen;
	const size_t tln = tcnp->cn_namelen;

	return (fln != tln) || memcmp(fcnp->cn_nameptr, tcnp->cn_nameptr, fln);
}
