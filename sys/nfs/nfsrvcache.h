/*	$NetBSD: nfsrvcache.h,v 1.17 2024/12/07 02:05:55 riastradh Exp $	*/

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
 *	@(#)nfsrvcache.h	8.3 (Berkeley) 3/30/95
 */

#ifndef _NFS_NFSRVCACHE_H_
#define _NFS_NFSRVCACHE_H_

#include <sys/types.h>
#include <sys/condvar.h>
#include <sys/queue.h>

#include <netinet/in.h>

/*
 * Definitions for the server recent request cache
 */

/* What makes two requests copies of one; compared as bytes, no holes. */
struct nfsrvkey {
	uint32_t	rk_xid;			/* rpc id number */
	uint32_t	rk_vers;		/* NFS version */
	uint32_t	rk_proc;		/* rpc proc number */
	uint32_t	rk_uid;			/* User */
	uint32_t	rk_len;			/* Length of the arguments */
	uint32_t	rk_sum;			/* and hash of the first ones */
	uint32_t	rk_family;		/* Address family */
	uint32_t	rk_scope;		/* IPv6: scope of the address */
	struct in6_addr	rk_addr;		/* Address; IPv4 in the first
						 * four bytes */
};

struct nfsrvcache {
	LIST_ENTRY(nfsrvcache) rc_hash;		/* Hash chain */
	TAILQ_ENTRY(nfsrvcache) rc_lru;		/* Kept replies */
	struct nfsrvkey	rc_key;
	void		*rc_reply;		/* The reply; NULL while the
						 * request is worked on */
	size_t		rc_replen;		/* and its length */
	time_t		rc_expire;		/* Uptime when it goes */
	u_int		rc_refs;		/* Threads that look at it */
	kcondvar_t	rc_cv;			/* and wait until it is done */
	bool		rc_hashed;		/* Is in the table */
};

/* Return values */
#define	RC_DROPIT	0
#define	RC_REPLY	1
#define	RC_DOIT		2

#endif	/* _NFS_NFSRVCACHE_H_ */
