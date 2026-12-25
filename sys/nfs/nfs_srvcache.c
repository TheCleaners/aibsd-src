/*	$NetBSD: nfs_srvcache.c,v 1.45 2009/03/15 17:20:10 cegger Exp $	*/

/*
 * Copyright (c) 1989, 1993
 *	The Regents of the University of California.  All rights reserved.
 *
 * This code is derived from software contributed to Berkeley by
 * Rick Macklem at The University of Guelph.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 *	@(#)nfs_srvcache.c	8.3 (Berkeley) 3/30/95
 */

/*
 * Reference: Chet Juszczak, "Improving the Performance and Correctness
 *		of an NFS Server", in Proc. Winter 1989 USENIX Conference,
 *		pages 53-63. San Diego, February 1989.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: nfs_srvcache.c,v 1.45 2009/03/15 17:20:10 cegger Exp $");

#include <sys/param.h>
#include <sys/condvar.h>
#include <sys/kauth.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/mbuf.h>
#include <sys/mutex.h>
#include <sys/pool.h>
#include <sys/socket.h>
#include <sys/socketvar.h>
#include <sys/systm.h>
#include <sys/vnode.h>

#include <uvm/uvm_extern.h>

#include <netinet/in.h>

#include <nfs/rpcv2.h>
#include <nfs/nfsproto.h>
#include <nfs/nfs.h>
#include <nfs/nfsrvcache.h>
#include <nfs/nfs_var.h>

/*
 * The duplicate request cache.
 *
 * A client that gets no answer sends its request again, with the same
 * transaction id: over UDP after a while, over TCP when it had to make
 * a new connection.  If the first copy was carried out and only the
 * reply was lost, carrying out the second one gives a wrong answer
 * (REMOVE: no such file) or does damage (WRITE: old data over new).
 *
 * Two requests are copies of one if the transaction id, the client's
 * address, the user, the version, the procedure and the arguments are
 * the same.  The id alone does not tell: several clients can share an
 * address, and each counts on its own.  The port is not looked at,
 * because a client that has to connect again often has a new one.
 *
 * - Every request has an entry from the time it is taken up until its
 *   reply is made.  The entry belongs to the request (nd_rc) and is
 *   never taken away from it.
 * - A copy that arrives meanwhile is dropped if it came over UDP: the
 *   reply to the first one goes to the same place.  Over TCP it came
 *   because the first connection was lost, and that reply with it, and
 *   the client will not ask again as long as the new one lasts.  So wait
 *   for the first copy to be done, and answer.
 * - The reply to a request that must not be done twice stays, and is the
 *   answer to later copies.  Entries of other requests end with them:
 *   there are many, and doing those again is right.
 * - Kept replies go when they are too old to be asked for, or, oldest
 *   first, when they take too much memory.
 */

static struct pool nfs_reqcache_pool;

#define	NFSRCHASH(key) \
	(&nfsrvhashtbl[((key)->rk_xid ^ (key)->rk_sum) & nfsrvhash])
static LIST_HEAD(nfsrvhash, nfsrvcache) *nfsrvhashtbl;
static u_long nfsrvhash;

static kmutex_t nfsrv_reqcache_lock;	/* all below, and the entries */
static TAILQ_HEAD(, nfsrvcache) nfsrv_kept;	/* oldest first */
static size_t nfsrv_keptsize;		/* memory of the kept replies */
static size_t nfsrv_keptmax;		/* and its limit */

/*
 * Seconds a reply is kept.  TCP gives a connection up after about ten
 * minutes without an answer; the client then repeats its requests over a
 * new one.
 */
#define	NFSRV_KEEPTIME	(15 * 60)

/*
 * Bytes of the arguments that are compared, by their hash.  This is all
 * of them, except for the data of WRITE and very long symbolic links.
 */
#define	NFSRV_SUMLEN	1024

/*
 * Static array that defines which nfs rpc's are nonidempotent
 */
static const bool nonidempotent[NFS_NPROCS] = {
	false,	/* NULL */
	false,	/* GETATTR */
	true,	/* SETATTR */
	false,	/* LOOKUP */
	false,	/* ACCESS */
	false,	/* READLINK */
	false,	/* READ */
	true,	/* WRITE */
	true,	/* CREATE */
	true,	/* MKDIR */
	true,	/* SYMLINK */
	true,	/* MKNOD */
	true,	/* REMOVE */
	true,	/* RMDIR */
	true,	/* RENAME */
	true,	/* LINK */
	false,	/* READDIR */
	false,	/* READDIRPLUS */
	false,	/* FSSTAT */
	false,	/* FSINFO */
	false,	/* PATHCONF */
	false,	/* COMMIT */
	false,	/* NOOP */
};

/*
 * Initialize the server request cache list
 */
void
nfsrv_initcache(void)
{

	/*
	 * A 512th of the memory: 8 MB, or 20000 replies, for 4 GB.  The
	 * more there is room for, the longer a busy server remembers.
	 */
	nfsrv_keptmax = MAX((size_t)physmem / 512 * PAGE_SIZE, 64 * 1024);

	mutex_init(&nfsrv_reqcache_lock, MUTEX_DEFAULT, IPL_NONE);
	nfsrvhashtbl = hashinit(MIN(nfsrv_keptmax / 512, 65536), HASH_LIST,
	    true, &nfsrvhash);
	TAILQ_INIT(&nfsrv_kept);
	pool_init(&nfs_reqcache_pool, sizeof(struct nfsrvcache), 0, 0, 0,
	    "nfsreqcachepl", &pool_allocator_nointr, IPL_NONE);
}

void
nfsrv_finicache(void)
{

	nfsrv_cleancache();
	pool_destroy(&nfs_reqcache_pool);
	hashdone(nfsrvhashtbl, HASH_LIST, nfsrvhash);
	mutex_destroy(&nfsrv_reqcache_lock);
}

/*
 * Length of the arguments, and a hash (FNV-1a) of the first ones.  The
 * header before them is left out: a client may make a new one for the
 * copy.
 */
static void
nfsrv_cachesum(const struct nfsrv_descript *nd, struct nfsrvkey *key)
{
	const struct mbuf *m;
	const uint8_t *p;
	uint32_t sum = 2166136261U;
	u_int i, n, len = 0;

	m = nd->nd_md;
	p = nd->nd_dpos;
	n = mtod(m, const uint8_t *) + m->m_len - p;
	for (;;) {
		for (i = 0; i < n && len + i < NFSRV_SUMLEN; i++)
			sum = (sum ^ p[i]) * 16777619U;
		len += n;
		if ((m = m->m_next) == NULL)
			break;
		p = mtod(m, const uint8_t *);
		n = m->m_len;
	}
	key->rk_len = len;
	key->rk_sum = sum;
}

/*
 * What makes two requests copies of one.  Returns false if the client's
 * address is of a kind that does not tell.
 */
static bool
nfsrv_cachekey(const struct nfsrv_descript *nd, struct nfsrvkey *key)
{
	const struct sockaddr_in *sin;
	const struct sockaddr_in6 *sin6;

	memset(key, 0, sizeof(*key));
	key->rk_xid = nd->nd_retxid;
	key->rk_vers = (nd->nd_flag & ND_NFSV3) ? NFS_VER3 : NFS_VER2;
	key->rk_proc = nd->nd_procnum;
	if (nd->nd_cr != NULL)
		key->rk_uid = kauth_cred_geteuid(nd->nd_cr);
	nfsrv_cachesum(nd, key);

	if (nd->nd_nam == NULL)
		return false;
	key->rk_family = mtod(nd->nd_nam, const struct sockaddr *)->sa_family;
	switch (key->rk_family) {
	case AF_INET:
		sin = mtod(nd->nd_nam, const struct sockaddr_in *);
		key->rk_addr.s6_addr32[0] = sin->sin_addr.s_addr;
		return true;
	case AF_INET6:
		sin6 = mtod(nd->nd_nam, const struct sockaddr_in6 *);
		key->rk_addr = sin6->sin6_addr;
		key->rk_scope = sin6->sin6_scope_id;
		return true;
	default:
		return false;
	}
}

static size_t
nfsrv_cachesize(const struct nfsrvcache *rp)
{

	return sizeof(*rp) + rp->rc_replen;
}

/*
 * Free an entry that is out of the table once nobody looks at it.
 */
static void
nfsrv_putcache(struct nfsrvcache *rp)
{

	KASSERT(mutex_owned(&nfsrv_reqcache_lock));

	if (rp->rc_hashed || rp->rc_refs != 0)
		return;
	if (rp->rc_reply != NULL)
		kmem_free(rp->rc_reply, rp->rc_replen);
	cv_destroy(&rp->rc_cv);
	pool_put(&nfs_reqcache_pool, rp);
}

/*
 * Take an entry out of the table.
 */
static void
nfsrv_dropcache(struct nfsrvcache *rp)
{

	KASSERT(mutex_owned(&nfsrv_reqcache_lock));
	KASSERT(rp->rc_hashed);

	LIST_REMOVE(rp, rc_hash);
	rp->rc_hashed = false;
	if (rp->rc_reply != NULL) {
		TAILQ_REMOVE(&nfsrv_kept, rp, rc_lru);
		KASSERT(nfsrv_keptsize >= nfsrv_cachesize(rp));
		nfsrv_keptsize -= nfsrv_cachesize(rp);
	}
	cv_broadcast(&rp->rc_cv);
	nfsrv_putcache(rp);
}

/*
 * Look for a request in the cache.
 *
 * - It is new, or its reply was not kept: enter it, RC_DOIT.
 * - A copy is being worked on: RC_DROPIT over UDP, wait over TCP.  The
 *   nfsd that works on it does not wait here, so it gets done.  No nfsd
 *   may be working on a gathered write; don't wait for those.
 * - It was done, and the reply is here: RC_REPLY with a copy of it.
 */
int
nfsrv_getcache(struct nfsrv_descript *nd, struct nfssvc_sock *slp,
    struct mbuf **repp)
{
	struct nfsrvcache *rp, *nrp;
	struct mbuf *m;
	bool canwait;

	KASSERT(nd->nd_rc == NULL);

	nrp = pool_get(&nfs_reqcache_pool, PR_WAITOK);
	memset(nrp, 0, sizeof(*nrp));
	if (!nfsrv_cachekey(nd, &nrp->rc_key)) {
		pool_put(&nfs_reqcache_pool, nrp);
		return RC_DOIT;
	}
	cv_init(&nrp->rc_cv, "nfsdrc");
	canwait = slp->ns_so->so_type == SOCK_STREAM &&
	    ((nd->nd_flag & ND_NFSV3) != 0 || nd->nd_procnum != NFSPROC_WRITE);

	mutex_enter(&nfsrv_reqcache_lock);
again:
	LIST_FOREACH(rp, NFSRCHASH(&nrp->rc_key), rc_hash) {
		if (memcmp(&rp->rc_key, &nrp->rc_key, sizeof(rp->rc_key)) == 0)
			break;
	}
	if (rp != NULL && rp->rc_reply != NULL &&
	    rp->rc_expire <= time_uptime) {
		nfsrv_dropcache(rp);
		rp = NULL;
	}

	if (rp == NULL) {
		nfsstats.srvcache_misses++;
		LIST_INSERT_HEAD(NFSRCHASH(&nrp->rc_key), nrp, rc_hash);
		nrp->rc_hashed = true;
		mutex_exit(&nfsrv_reqcache_lock);
		nd->nd_rc = nrp;
		return RC_DOIT;
	}

	if (rp->rc_reply == NULL) {
		nfsstats.srvcache_inproghits++;
		if (canwait) {
			rp->rc_refs++;
			while (rp->rc_hashed && rp->rc_reply == NULL)
				cv_wait(&rp->rc_cv, &nfsrv_reqcache_lock);
			rp->rc_refs--;
			nfsrv_putcache(rp);
			goto again;
		}
		mutex_exit(&nfsrv_reqcache_lock);
		cv_destroy(&nrp->rc_cv);
		pool_put(&nfs_reqcache_pool, nrp);
		return RC_DROPIT;
	}

	nfsstats.srvcache_nonidemdonehits++;
	TAILQ_REMOVE(&nfsrv_kept, rp, rc_lru);
	TAILQ_INSERT_TAIL(&nfsrv_kept, rp, rc_lru);
	rp->rc_expire = time_uptime + NFSRV_KEEPTIME;
	rp->rc_refs++;
	mutex_exit(&nfsrv_reqcache_lock);
	cv_destroy(&nrp->rc_cv);
	pool_put(&nfs_reqcache_pool, nrp);

	/* Leave room for the headers below, like nfs_rephead(). */
	m = m_gethdr(M_WAIT, MT_DATA);
	MCLAIM(m, &nfs_mowner);
	if (max_hdr + rp->rc_replen > MHLEN)
		m_clget(m, M_WAIT);
	m->m_data += max_hdr;
	m->m_len = rp->rc_replen;
	memcpy(mtod(m, void *), rp->rc_reply, rp->rc_replen);
	*repp = m;

	mutex_enter(&nfsrv_reqcache_lock);
	rp->rc_refs--;
	nfsrv_putcache(rp);
	mutex_exit(&nfsrv_reqcache_lock);
	return RC_REPLY;
}

/*
 * A request is finished: keep the reply, if a copy of the request would
 * need it, or forget the request.  Without a reply (NULL) it is always
 * forgotten.  Every request that nfsrv_getcache() said to do must end
 * here, or copies of it would be dropped for ever.
 */
void
nfsrv_updatecache(struct nfsrv_descript *nd, struct mbuf *reply)
{
	struct nfsrvcache *rp;
	struct mbuf *m;
	void *buf = NULL;
	size_t len = 0;

	rp = nd->nd_rc;
	if (rp == NULL)
		return;
	nd->nd_rc = NULL;

	if (reply != NULL && nonidempotent[nd->nd_procnum]) {
		/* The packet header has no length yet. */
		for (m = reply; m != NULL; m = m->m_next)
			len += m->m_len;
		/* These replies are a few hundred bytes. */
		KASSERTMSG(max_hdr + len <= MCLBYTES, "procedure %u: %zu",
		    nd->nd_procnum, len);
		if (max_hdr + len <= MCLBYTES) {
			buf = kmem_alloc(len, KM_SLEEP);
			m_copydata(reply, 0, len, buf);
		}
	}

	mutex_enter(&nfsrv_reqcache_lock);
	KASSERT(rp->rc_hashed);
	KASSERT(rp->rc_reply == NULL);
	if (buf == NULL) {
		nfsrv_dropcache(rp);
		mutex_exit(&nfsrv_reqcache_lock);
		return;
	}
	rp->rc_reply = buf;
	rp->rc_replen = len;
	rp->rc_expire = time_uptime + NFSRV_KEEPTIME;
	TAILQ_INSERT_TAIL(&nfsrv_kept, rp, rc_lru);
	nfsrv_keptsize += nfsrv_cachesize(rp);
	cv_broadcast(&rp->rc_cv);
	while ((rp = TAILQ_FIRST(&nfsrv_kept)) != NULL &&
	    (nfsrv_keptsize > nfsrv_keptmax || rp->rc_expire <= time_uptime))
		nfsrv_dropcache(rp);
	mutex_exit(&nfsrv_reqcache_lock);
}

/*
 * Clean out the cache. Called when the last nfsd terminates.
 */
void
nfsrv_cleancache(void)
{
	struct nfsrvcache *rp;

	mutex_enter(&nfsrv_reqcache_lock);
	while ((rp = TAILQ_FIRST(&nfsrv_kept)) != NULL)
		nfsrv_dropcache(rp);
	KASSERT(nfsrv_keptsize == 0);
	mutex_exit(&nfsrv_reqcache_lock);
}
