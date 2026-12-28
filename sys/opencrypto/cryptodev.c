/*	$NetBSD: cryptodev.c,v 1.139 2026/09/22 14:46:27 riastradh Exp $ */
/*	$FreeBSD: src/sys/opencrypto/cryptodev.c,v 1.4.2.4 2003/06/03 00:09:02 sam Exp $	*/
/*	$OpenBSD: cryptodev.c,v 1.53 2002/07/10 22:21:30 mickey Exp $	*/

/*-
 * Copyright (c) 2008 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Coyote Point Systems, Inc.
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
 * Copyright (c) 2001 Theo de Raadt
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * 1. Redistributions of source code must retain the above copyright
 *   notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *   notice, this list of conditions and the following disclaimer in the
 *   documentation and/or other materials provided with the distribution.
 * 3. The name of the author may not be used to endorse or promote products
 *   derived from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 * Effort sponsored in part by the Defense Advanced Research Projects
 * Agency (DARPA) and Air Force Research Laboratory, Air Force
 * Materiel Command, USAF, under agreement number F30602-01-2-0537.
 *
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: cryptodev.c,v 1.139 2026/09/22 14:46:27 riastradh Exp $");

#include <sys/param.h>

#include <sys/atomic.h>
#include <sys/compat_stub.h>
#include <sys/conf.h>
#include <sys/device.h>
#include <sys/errno.h>
#include <sys/file.h>
#include <sys/filedesc.h>
#include <sys/kauth.h>
#include <sys/kmem.h>
#include <sys/malloc.h>
#include <sys/mbuf.h>
#include <sys/md5.h>
#include <sys/module.h>
#include <sys/poll.h>
#include <sys/pool.h>
#include <sys/sdt.h>
#include <sys/select.h>
#include <sys/sha1.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/systm.h>

#include "ioconf.h"

#ifdef _KERNEL_OPT
#include "opt_ocf.h"
#include "opt_compat_netbsd.h"
#endif

#include <opencrypto/cryptodev.h>
#include <opencrypto/cryptodev_internal.h>
#include <opencrypto/ocryptodev.h>
#include <opencrypto/xform.h>

#include "ioconf.h"

#define	CRYPTOP_IOV_MAX	(256*1024 - 4) /* XXX ??? */

/* Largest parameter of a key operation, in bits. */
#define	CRYPTKOP_NBITS_MAX	65536

/*
 * How much memory the asynchronous requests of one open file may hold,
 * from their start until their results are collected.
 */
#define	CRYPTODEV_HELD_MAX	(16*1024*1024)

static kmutex_t cryptodev_mtx;

struct csession {
	TAILQ_ENTRY(csession) next;
	kmutex_t	lock;
	uint64_t	sid;
	uint32_t	ses;
	volatile uint32_t	refcnt;

	uint32_t	cipher;		/* note: shares name space in crd_alg */
	const struct enc_xform *txform;
	uint32_t	mac;		/* note: shares name space in crd_alg */
	const struct auth_hash *thash;
	uint32_t	comp_alg;	/* note: shares name space in crd_alg */
	const struct comp_algo *tcomp;

	void *		key;
	int		keylen;

	void *		mackey;
	int		mackeylen;
};

struct fcrypt {
	TAILQ_HEAD(csessionlist, csession) csessions;
	TAILQ_HEAD(crprethead, cryptop) crp_ret_mq;
	TAILQ_HEAD(krprethead, cryptkop) crp_ret_mkq;
	uint32_t	sesn;
	struct selinfo	sinfo;
	uint32_t	requestid;
	u_int		pending;	/* requests before their callback */
	size_t		held;		/* bytes of requests and results */
	kcondvar_t	cv;		/* pending became 0 */
	struct timespec atime;
	struct timespec mtime;
	struct timespec btime;
	kmutex_t	lock;
};

/* For our fixed-size allocations */
static struct pool fcrpl;
static struct pool csepl;

/* Declaration of master device (fd-cloning/ctxt-allocating) entrypoints */
static int	cryptoopen(dev_t dev, int flag, int mode, struct lwp *l);
static int	cryptoread(dev_t dev, struct uio *uio, int ioflag);
static int	cryptowrite(dev_t dev, struct uio *uio, int ioflag);
static int	cryptoselect(dev_t dev, int rw, struct lwp *l);

static bool	crypto_detaching = false;
static int	crypto_refcount = 0;	/* Prevent detaching while in use */

static int
crypto_refcount_get(void)
{
	int error;

	mutex_enter(&cryptodev_mtx);
	if (crypto_detaching) {
		error = SET_ERROR(ENXIO);
	} else if (crypto_refcount == INT_MAX) {
		error = SET_ERROR(EBUSY);
	} else {
		crypto_refcount++;
		error = 0;
	}
	mutex_exit(&cryptodev_mtx);

	return error;
}

static void
crypto_refcount_put(void)
{

	mutex_enter(&cryptodev_mtx);
	KASSERT(crypto_refcount > 0);
	crypto_refcount--;
	mutex_exit(&cryptodev_mtx);
}

/* Declaration of cloned-device (per-ctxt) entrypoints */
static int	cryptof_read(struct file *, off_t *, struct uio *,
    kauth_cred_t, int);
static int	cryptof_write(struct file *, off_t *, struct uio *,
    kauth_cred_t, int);
static int	cryptof_ioctl(struct file *, u_long, void *);
static int	cryptof_close(struct file *);
static int 	cryptof_poll(struct file *, int);
static int 	cryptof_stat(struct file *, struct stat *);

static const struct fileops cryptofops = {
	.fo_name = "cryptof",
	.fo_read = cryptof_read,
	.fo_write = cryptof_write,
	.fo_ioctl = cryptof_ioctl,
	.fo_fcntl = fnullop_fcntl,
	.fo_poll = cryptof_poll,
	.fo_stat = cryptof_stat,
	.fo_close = cryptof_close,
	.fo_kqfilter = fnullop_kqfilter,
	.fo_restart = fnullop_restart,
};

static struct	csession *cse_find(struct fcrypt *, uint32_t);
static int	cse_delete(struct fcrypt *, uint32_t);
static bool	cse_add(struct fcrypt *, struct csession *, uint32_t *);
static bool	cse_create(struct fcrypt *, uint64_t, void *,
    uint64_t, void *, uint64_t, uint32_t, uint32_t, uint32_t,
    const struct enc_xform *, const struct auth_hash *,
    const struct comp_algo *, uint32_t *);
static void	cse_free(struct csession *);

static int	cryptodev_key(struct crypt_kop *);
static int	cryptodev_mkey(struct fcrypt *, struct crypt_n_kop *, size_t);
static void	cryptodev_msessionfin(struct fcrypt *, size_t, uint32_t *);

static void	cryptodev_cb(struct cryptop *);
static void	cryptodevkey_cb(struct cryptkop *);

static void	cryptodev_mcb(struct cryptop *);
static void	cryptodevkey_mcb(struct cryptkop *);

static size_t 	cryptodev_getmstatus(struct fcrypt *, struct crypt_result *,
    size_t);
static int	cryptodev_getstatus(struct fcrypt *, struct crypt_result *);

static struct cryptop_data *
cod_ctor(struct cryptop_data *cod, struct csession *cse, size_t iov_len)
{

	KASSERT(iov_len <= CRYPTOP_IOV_MAX);

	memset(cod, 0, sizeof(*cod));
	cod->cse = cse;
	cod->iov_len = iov_len;
	cod->uio.uio_iovcnt = 1;
	cod->uio.uio_resid = 0;
	cod->uio.uio_rw = UIO_WRITE;
	cod->uio.uio_iov = cod->iovec;
	UIO_SETUP_SYSSPACE(&cod->uio);

	/* the iov needs to be big enough to handle the uncompressed data.... */
	cod->uio.uio_iov[0].iov_len = cod->iov_len;
	if (cod->iov_len > 0)
		cod->uio.uio_iov[0].iov_base = kmem_zalloc(iov_len, KM_SLEEP);
	cod->uio.uio_resid = cod->uio.uio_iov[0].iov_len;
	DPRINTF("lid[%u]: uio.iov_base %p malloced %zu bytes\n",
		CRYPTO_SESID2LID(cse->sid),
		cod->uio.uio_iov[0].iov_base, cod->iov_len);
	return cod;
}

static void
cod_dtor(struct cryptop_data *cod)
{
	DPRINTF("lid[%u]: uio.iov_base %p freeing %zu bytes\n",
		CRYPTO_SESID2LID(cod->cse->sid),
		cod->uio.uio_iov[0].iov_base, cod->iov_len);
	if (cod->iov_len && cod->uio.uio_iov[0].iov_base) {
		kmem_free(cod->uio.uio_iov[0].iov_base, cod->iov_len);
		cod->uio.uio_iov[0].iov_base = NULL;
	}
}

/* Memory that a request of cryptodev_mop() counts for. */
static size_t
cryptodev_crp_size(const struct cryptop *crp)
{

	return sizeof(*crp) + crp->cod.iov_len;
}

/* Free a request of cryptodev_mop() and its reference to the session. */
static void
cryptodev_crp_free(struct cryptop *crp)
{
	struct csession *cse = crp->cod.cse;

	cod_dtor(&crp->cod);
	crypto_freereq(crp);
	cse_free(cse);
}

static size_t
cryptodev_param_size(const struct crparam *kp)
{

	return howmany((size_t)kp->crp_nbits, 8);
}

/* Memory that a request of cryptodev_mkey() counts for. */
static size_t
cryptodev_krp_size(const struct cryptkop *krp)
{
	size_t i, size = sizeof(*krp);

	for (i = 0; i < krp->krp_iparams + krp->krp_oparams; i++)
		size += cryptodev_param_size(&krp->krp_param[i]);
	return size;
}

/* Free a request of cryptodev_kgetreq(). */
static void
cryptodev_krp_free(struct cryptkop *krp)
{
	size_t i, size;

	for (i = 0; i < CRK_MAXPARAM; i++) {
		struct crparam *kp = &krp->krp_param[i];

		if (kp->crp_p == NULL)
			continue;
		size = cryptodev_param_size(kp);
		KASSERT(size > 0);
		explicit_memset(kp->crp_p, 0, size);
		kmem_free(kp->crp_p, size);
	}
	mutex_destroy(&krp->krp_lock);
	cv_destroy(&krp->krp_cv);
	crypto_kfreereq(krp);
}

/*
 * Count a request that is about to be dispatched, unless the requests
 * and uncollected results of this file hold too much memory.
 */
static int
cryptodev_start(struct fcrypt *fcr, size_t size)
{
	int error = 0;

	mutex_enter(&fcr->lock);
	if (size > CRYPTODEV_HELD_MAX - fcr->held) {
		error = SET_ERROR(ENOMEM);
	} else {
		fcr->held += size;
		fcr->pending++;
	}
	mutex_exit(&fcr->lock);

	return error;
}

/* The callback put a result on its queue. */
static void
cryptodev_finish(struct fcrypt *fcr)
{

	KASSERT(mutex_owned(&fcr->lock));
	KASSERT(fcr->pending > 0);

	selnotify(&fcr->sinfo, 0, 0);
	if (--fcr->pending == 0)
		cv_broadcast(&fcr->cv);
}

/* Take a result off its queue. */
static void
cryptodev_crp_dequeue(struct fcrypt *fcr, struct cryptop *crp)
{

	KASSERT(mutex_owned(&fcr->lock));
	KASSERT(fcr->held >= cryptodev_crp_size(crp));

	TAILQ_REMOVE(&fcr->crp_ret_mq, crp, crp_next);
	fcr->held -= cryptodev_crp_size(crp);
}

static void
cryptodev_krp_dequeue(struct fcrypt *fcr, struct cryptkop *krp)
{

	KASSERT(mutex_owned(&fcr->lock));
	KASSERT(fcr->held >= cryptodev_krp_size(krp));

	TAILQ_REMOVE(&fcr->crp_ret_mkq, krp, krp_next);
	fcr->held -= cryptodev_krp_size(krp);
}

static void
fcrypt_settime(struct fcrypt *fcr)
{
	mutex_enter(&fcr->lock);
	fcr->mtime = fcr->atime;
	mutex_exit(&fcr->lock);
}

static struct fcrypt *
fcrypt_ctor(void)
{
	struct fcrypt *fcr;

	fcr = pool_get(&fcrpl, PR_WAITOK);
	getnanotime(&fcr->btime);
	fcr->atime = fcr->mtime = fcr->btime;
	TAILQ_INIT(&fcr->csessions);
	TAILQ_INIT(&fcr->crp_ret_mq);
	TAILQ_INIT(&fcr->crp_ret_mkq);
	selinit(&fcr->sinfo);
	/*
	 * Don't ever return session 0, to allow detection of
	 * failed creation attempts with multi-create ioctl.
	 */
	fcr->sesn = 1;
	fcr->requestid = 1;
	fcr->pending = 0;
	fcr->held = 0;
	mutex_init(&fcr->lock, MUTEX_DEFAULT, IPL_NONE);
	cv_init(&fcr->cv, "crydrain");

	return fcr;
}

static void
fcrypt_dtor(struct fcrypt *fcr)
{
	struct csession *cse;
	struct cryptop *crp;
	struct cryptkop *krp;

	/* The callbacks use fcr. */
	mutex_enter(&fcr->lock);
	while (fcr->pending != 0)
		cv_wait(&fcr->cv, &fcr->lock);

	/* Nobody can collect these results any more. */
	while ((crp = TAILQ_FIRST(&fcr->crp_ret_mq)) != NULL) {
		cryptodev_crp_dequeue(fcr, crp);
		mutex_exit(&fcr->lock);
		cryptodev_crp_free(crp);
		mutex_enter(&fcr->lock);
	}
	while ((krp = TAILQ_FIRST(&fcr->crp_ret_mkq)) != NULL) {
		cryptodev_krp_dequeue(fcr, krp);
		mutex_exit(&fcr->lock);
		cryptodev_krp_free(krp);
		mutex_enter(&fcr->lock);
	}
	KASSERT(fcr->held == 0);
	mutex_exit(&fcr->lock);

	while ((cse = TAILQ_FIRST(&fcr->csessions))) {
		TAILQ_REMOVE(&fcr->csessions, cse, next);
		KASSERT(atomic_load_relaxed(&cse->refcnt) == 1);
		cse_free(cse);
	}
	seldestroy(&fcr->sinfo);
	cv_destroy(&fcr->cv);
	mutex_destroy(&fcr->lock);

	pool_put(&fcrpl, fcr);
}

/*
 * sysctl-able control variables for /dev/crypto now defined in crypto.c:
 * crypto_usercrypto, crypto_userasymcrypto, crypto_devallowsoft.
 */

/* ARGSUSED */
int
cryptof_read(file_t *fp, off_t *poff,
    struct uio *uio, kauth_cred_t cred, int flags)
{
	return SET_ERROR(EIO);
}

/* ARGSUSED */
int
cryptof_write(file_t *fp, off_t *poff,
    struct uio *uio, kauth_cred_t cred, int flags)
{
	return SET_ERROR(EIO);
}

/* ARGSUSED */
int
cryptof_ioctl(struct file *fp, u_long cmd, void *data)
{
	struct fcrypt *fcr = fp->f_fcrypt;
	struct csession *cse;
	struct session_op *sop;
	struct session_n_op *snop;
	struct crypt_op *cop;
	struct crypt_mop *mop;
	struct crypt_mkop *mkop;
	struct crypt_n_op *cnop;
	struct crypt_n_kop *knop;
	struct crypt_sgop *sgop;
	struct crypt_sfop *sfop;
	struct cryptret *crypt_ret;
	struct crypt_result *crypt_res;
	uint32_t ses;
	uint32_t *sesid;
	int error = 0;
	size_t len;

	/* backwards compatibility */
        file_t *criofp;
	struct fcrypt *criofcr;
	int criofd;

	mutex_enter(&fcr->lock);
	getnanotime(&fcr->atime);
	mutex_exit(&fcr->lock);

	switch (cmd) {
        case CRIOGET:   /* XXX deprecated, remove after 5.0 */
		error = crypto_refcount_get();
		if (error)
			return error;
		if ((error = fd_allocfile(&criofp, &criofd)) != 0) {
			crypto_refcount_put();
			return error;
		}
		criofcr = fcrypt_ctor();
		error = fd_clone(criofp, criofd, (FREAD|FWRITE),
		    &cryptofops, criofcr);
		KASSERTMSG(error == EMOVEFD, "error=%d", error);
		*(uint32_t *)data = criofd;
		return 0;
	case CIOCGSESSION:
		sop = (struct session_op *)data;
		error = cryptodev_session(fcr, sop);
		DPRINTF("create(%#x) error = %d\n", sop->ses, error);
		break;
	case CIOCNGSESSION:
		sgop = (struct crypt_sgop *)data;
		if (sgop->count <= 0 || sgop->count >
		    MIN(CRYPTODEV_OPS_MAX, SIZE_MAX/sizeof(*snop))) {
			error = SET_ERROR(EINVAL);
			break;
		}
		len = sgop->count * sizeof(*snop);
		snop = kmem_alloc(len, KM_SLEEP);
		error = copyin(sgop->sessions, snop, len);
		if (!error) {
			fcrypt_settime(fcr);
			error = cryptodev_msession(fcr, snop, sgop->count);
			if (!error) {
				error = copyout(snop, sgop->sessions, len);
			}
		}
		kmem_free(snop, len);
		break;
	case CIOCFSESSION:
		fcrypt_settime(fcr);
		ses = *(uint32_t *)data;
		error = cse_delete(fcr, ses);
		DPRINTF("destroy(%#x) error = %d\n", ses, error);
		break;
	case CIOCNFSESSION:
		fcrypt_settime(fcr);
		sfop = (struct crypt_sfop *)data;
		if (sfop->count <= 0 || sfop->count >
		    MIN(CRYPTODEV_OPS_MAX, SIZE_MAX/sizeof(*sesid))) {
			error = SET_ERROR(EINVAL);
			break;
		}
		len = sfop->count * sizeof(*sesid);
		sesid = kmem_alloc(len, KM_SLEEP);
		error = copyin(sfop->sesid, sesid, len);
		if (!error) {
			cryptodev_msessionfin(fcr, sfop->count, sesid);
		}
		kmem_free(sesid, len);
		break;
	case CIOCCRYPT:
		fcrypt_settime(fcr);
		cop = (struct crypt_op *)data;
		cse = cse_find(fcr, cop->ses);
		if (cse == NULL) {
			DPRINTF("cse_find failed %#x\n", cop->ses);
			return SET_ERROR(EINVAL);
		}
		error = cryptodev_op(cse, cop, curlwp);
		cse_free(cse);
		DPRINTF("cryptodev_op error = %d\n", error);
		break;
	case CIOCNCRYPTM:
		fcrypt_settime(fcr);
		mop = (struct crypt_mop *)data;
		if (mop->count <= 0 || mop->count >
		    MIN(CRYPTODEV_OPS_MAX, SIZE_MAX/sizeof(*cnop))) {
			error = SET_ERROR(EINVAL);
			break;
		}
		len = mop->count * sizeof(*cnop);
		cnop = kmem_alloc(len, KM_SLEEP);
		error = copyin(mop->reqs, cnop, len);
		if (!error) {
			error = cryptodev_mop(fcr, cnop, mop->count, curlwp);
			if (!error) {
				error = copyout(cnop, mop->reqs, len);
			}
		}
		kmem_free(cnop, len);
		break;
	case CIOCKEY:
		error = cryptodev_key((struct crypt_kop *)data);
		DPRINTF("cryptodev_key error = %d\n", error);
		break;
	case CIOCNFKEYM:
		fcrypt_settime(fcr);
		mkop = (struct crypt_mkop *)data;
		if (mkop->count <= 0 || mkop->count >
		    MIN(CRYPTODEV_OPS_MAX, SIZE_MAX/sizeof(*knop))) {
			error = SET_ERROR(EINVAL);
			break;
		}
		len = mkop->count * sizeof(*knop);
		knop = kmem_alloc(len, KM_SLEEP);
		error = copyin(mkop->reqs, knop, len);
		if (!error) {
			error = cryptodev_mkey(fcr, knop, mkop->count);
			if (!error)
				error = copyout(knop, mkop->reqs, len);
		}
		kmem_free(knop, len);
		break;
	case CIOCASYMFEAT:
		error = crypto_getfeat((int *)data);
		break;
	case CIOCNCRYPTRETM:
		fcrypt_settime(fcr);
		crypt_ret = (struct cryptret *)data;
		if (crypt_ret->count <= 0 || crypt_ret->count >
		    MIN(CRYPTODEV_OPS_MAX, SIZE_MAX/sizeof(*crypt_res))) {
			error = SET_ERROR(EINVAL);
			break;
		}
		len = crypt_ret->count * sizeof(*crypt_res);
		crypt_res = kmem_alloc(len, KM_SLEEP);
		error = copyin(crypt_ret->results, crypt_res, len);
		if (error)
			goto reterr;
		crypt_ret->count = cryptodev_getmstatus(fcr, crypt_res,
		    crypt_ret->count);
		error = copyout(crypt_res, crypt_ret->results, len);
reterr:
		kmem_free(crypt_res, len);
		break;
	case CIOCNCRYPTRET:
		error = cryptodev_getstatus(fcr, (struct crypt_result *)data);
		break;
	default:
		/* Check for backward compatible commands */

		MODULE_HOOK_CALL(ocryptof_50_hook, (fp, cmd, data),
		    enosys(), error);
		if (error == ENOSYS)
			error = SET_ERROR(EINVAL);
		return error;
	}
	return error;
}

/*
 * Check the length of a request.  A cipher needs whole blocks, after the
 * initialization vector if the caller did not pass it separately.
 */
static bool
cryptodev_len_ok(const struct csession *cse, uint32_t len, const void *iv)
{
	const struct enc_xform *txform = cse->txform;
	const uint32_t ivsize = txform == NULL || iv != NULL ? 0 :
	    txform->ivsize;

	if (txform == NULL)
		return true;
	return len >= txform->blocksize + ivsize &&
	    (len - ivsize) % txform->blocksize == 0;
}

/*
 * Copy in the data of a request and fill in its descriptors.  They are
 * always ordered compression, hash, cipher, each if the session has it.
 *
 * XXX: If we're going to compress then hash or encrypt, we need to be
 * able to pass on the new size of the data.
 */
static int
cryptodev_fill(struct cryptop *crp, struct csession *cse, u_int op,
    u_int opflags, uint32_t len, const void *src, const void *iv,
    const void *mac)
{
	struct cryptop_data *cod = &crp->cod;
	struct cryptodesc *crd, *crde = NULL, *crda = NULL, *crdc = NULL;
	int error;

	crd = crp->crp_desc;
	if (cse->tcomp) {
		crdc = crd;
		crd = crd->crd_next;
	}
	if (cse->thash) {
		crda = crd;
		crd = crd->crd_next;
	}
	if (cse->txform)
		crde = crd;

	if (iv != NULL && (crde == NULL || cse->txform->ivsize == 0))
		return SET_ERROR(EINVAL);
	if (mac != NULL && crda == NULL)
		return SET_ERROR(EINVAL);

	error = copyin(src, cod->uio.uio_iov[0].iov_base, len);
	if (error)
		return error;

	crp->crp_flags = CRYPTO_F_IOV | (opflags & COP_F_BATCH);

	if (crdc) {
		if (op == COP_COMP)
			crdc->crd_flags |= CRD_F_COMP;
		/* more data to follow? */
		if (opflags & COP_F_MORE)
			crp->crp_flags |= CRYPTO_F_MORE;
		crdc->crd_len = len;
		crdc->crd_inject = 0;

		crdc->crd_alg = cse->comp_alg;
		crdc->crd_key = NULL;
		crdc->crd_klen = 0;
	}

	if (crda) {
		crda->crd_skip = 0;
		crda->crd_len = len;
		crda->crd_inject = 0;	/* ??? */

		crda->crd_alg = cse->mac;
		crda->crd_key = cse->mackey;
		crda->crd_klen = cse->mackeylen * 8;

		/* The drivers store the hash also if nobody asks for it. */
		crp->crp_mac = crp->tmp_mac;
	}

	if (crde) {
		if (op == COP_ENCRYPT)
			crde->crd_flags |= CRD_F_ENCRYPT;
		crde->crd_len = len;
		crde->crd_inject = 0;

		if (cse->cipher == CRYPTO_AES_GCM_16 && crda)
			crda->crd_len = 0;
		else if (cse->cipher == CRYPTO_AES_GMAC)
			crde->crd_len = 0;	/* nothing to encrypt */

		crde->crd_alg = cse->cipher;
		crde->crd_key = cse->key;
		crde->crd_klen = cse->keylen * 8;

		if (iv != NULL) {
			error = copyin(iv, crp->tmp_iv, cse->txform->ivsize);
			if (error)
				return error;
			memcpy(crde->crd_iv, crp->tmp_iv, cse->txform->ivsize);
			crde->crd_flags |= CRD_F_IV_EXPLICIT | CRD_F_IV_PRESENT;
			crde->crd_skip = 0;
		} else {
			/* The data starts with the IV, if there is one. */
			if (cse->txform->ivsize != 0 &&
			    !(crde->crd_flags & CRD_F_ENCRYPT))
				crde->crd_flags |= CRD_F_IV_PRESENT;
			crde->crd_skip = cse->txform->ivsize;
			if (crde->crd_len != 0)
				crde->crd_len -= cse->txform->ivsize;
		}
	}

	crp->crp_ilen = len;
	crp->crp_buf = &cod->uio;
	crp->crp_sid = cse->sid;
	crp->crp_opaque = cod;

	return 0;
}

int
cryptodev_op(struct csession *cse, struct crypt_op *cop, struct lwp *l)
{
	struct cryptop *crp = NULL;
	struct cryptop_data *cod = NULL;
	int error;
	size_t iov_len = cop->len;
	size_t dst_len;	/* copyout size */

	if (cop->len > CRYPTOP_IOV_MAX || cop->dst_len > CRYPTOP_IOV_MAX)
		return E2BIG;

	if (!cryptodev_len_ok(cse, cop->len, cop->iv))
		return SET_ERROR(EINVAL);

	if (cse->tcomp == NULL && cse->txform == NULL && cse->thash == NULL)
		return SET_ERROR(EINVAL);

	DPRINTF("[%u]: iov_len %zu\n",
		CRYPTO_SESID2LID(cse->sid), iov_len);
	if ((cse->tcomp) && cop->dst_len) {
		if (iov_len < cop->dst_len) {
			/* Need larger iov to deal with decompress */
			iov_len = cop->dst_len;
		}
		DPRINTF("iov_len -> %zu for decompress\n", iov_len);
	}


	crp = crypto_getreq((cse->tcomp != NULL)
	    + (cse->txform != NULL) + (cse->thash != NULL));
	if (crp == NULL) {
		error = SET_ERROR(ENOMEM);
		goto bail;
	}
	cod = cod_ctor(&crp->cod, cse, iov_len);
	DPRINTF("lid[%u]: crp %p\n", CRYPTO_SESID2LID(cse->sid), crp);

	error = cryptodev_fill(crp, cse, cop->op, cop->flags, cop->len,
	    cop->src, cop->iv, cop->mac);
	if (error)
		goto bail;
	crp->crp_callback = cryptodev_cb;

	cv_init(&crp->crp_cv, "crydev");
	crypto_dispatch(crp);
	mutex_enter(&cse->lock);
	while (!(crp->crp_devflags & CRYPTODEV_F_RET)) {
		DPRINTF("cse->sid[%u]: sleeping on cv %p for crp %p\n",
			(uint32_t)cse->sid, &crp->crp_cv, crp);
		cv_wait(&crp->crp_cv, &cse->lock);	/* XXX cv_wait_sig? */
	}
	mutex_exit(&cse->lock);
	cv_destroy(&crp->crp_cv);

	if (crp->crp_etype != 0) {
		DPRINTF("crp_etype %d\n", crp->crp_etype);
		error = crp->crp_etype;
		goto bail;
	}

	dst_len = crp->crp_ilen;
	/* let the user know how much data was returned */
	if (crp->crp_olen) {
		if (crp->crp_olen > (cop->dst_len ? cop->dst_len : cop->len)) {
			error = SET_ERROR(ENOSPC);
			goto bail;
		}
		dst_len = cop->dst_len = crp->crp_olen;
	}

	if (cop->dst) {
		DPRINTF("copyout %zu bytes to %p\n", dst_len, cop->dst);
	}
	if (cop->dst &&
	    (error = copyout(cod->uio.uio_iov[0].iov_base, cop->dst, dst_len)))
	{
		DPRINTF("copyout error %d\n", error);
		goto bail;
	}

	if (cop->mac &&
	    (error = copyout(crp->crp_mac, cop->mac, cse->thash->authsize))) {
		DPRINTF("mac copyout error %d\n", error);
		goto bail;
	}


bail:
	if (cod)
		cod_dtor(cod);
	if (crp)
		crypto_freereq(crp);
	return error;
}

static void
cryptodev_cb(struct cryptop *crp)
{
	struct cryptop_data *cod = crp->crp_opaque;
	DPRINTF("cod = %p\n", cod);

	mutex_enter(&cod->cse->lock);
	crp->crp_devflags |= CRYPTODEV_F_RET;
	cv_signal(&crp->crp_cv);
	mutex_exit(&cod->cse->lock);
}

static void
cryptodev_mcb(struct cryptop *crp)
{
	struct fcrypt *fcr = crp->fcrp;

	mutex_enter(&fcr->lock);
	TAILQ_INSERT_TAIL(&fcr->crp_ret_mq, crp, crp_next);
	cryptodev_finish(fcr);
	mutex_exit(&fcr->lock);
}

static void
cryptodevkey_cb(struct cryptkop *krp)
{

	mutex_enter(&krp->krp_lock);
	krp->krp_devflags |= CRYPTODEV_F_RET;
	cv_signal(&krp->krp_cv);
	mutex_exit(&krp->krp_lock);
}

static void
cryptodevkey_mcb(struct cryptkop *krp)
{
	struct fcrypt *fcr = krp->fcrp;

	mutex_enter(&fcr->lock);
	TAILQ_INSERT_TAIL(&fcr->crp_ret_mkq, krp, krp_next);
	cryptodev_finish(fcr);
	mutex_exit(&fcr->lock);
}

/* How many parameters the key operations have. */
static const struct {
	uint16_t	in;
	uint16_t	out;
} cryptodev_kop_params[] = {
	[CRK_MOD_EXP]		= { 3, 1 },
	[CRK_MOD_EXP_CRT]	= { 6, 1 },
	[CRK_DSA_SIGN]		= { 5, 2 },
	[CRK_DSA_VERIFY]	= { 7, 0 },
	[CRK_DH_COMPUTE_KEY]	= { 3, 1 },
	[CRK_MOD_ADD]		= { 3, 1 },
	[CRK_MOD_ADDINV]	= { 2, 1 },
	[CRK_MOD_SUB]		= { 3, 1 },
	[CRK_MOD_MULT]		= { 3, 1 },
	[CRK_MOD_MULTINV]	= { 2, 1 },
	[CRK_MOD]		= { 2, 1 },
};
CTASSERT(__arraycount(cryptodev_kop_params) == CRK_ALGORITHM_MAX + 1);

/*
 * Make a request for a key operation and copy in its input parameters.
 */
static int
cryptodev_kgetreq(uint32_t op, u_int iparams, u_int oparams,
    const struct crparam *param, struct cryptkop **krpp)
{
	struct cryptkop *krp;
	size_t i, size;
	int error;

	if (iparams + oparams > CRK_MAXPARAM)
		return SET_ERROR(EFBIG);
	if (op >= __arraycount(cryptodev_kop_params) ||
	    iparams != cryptodev_kop_params[op].in ||
	    oparams != cryptodev_kop_params[op].out)
		return SET_ERROR(EINVAL);
	for (i = 0; i < iparams + oparams; i++)
		if (param[i].crp_nbits > CRYPTKOP_NBITS_MAX)
			return SET_ERROR(E2BIG);

	krp = crypto_kgetreq(1, PR_WAITOK);
	if (krp == NULL) {
		/* limited by opencrypto.crypto_ret_kq.maxlen */
		return SET_ERROR(ENOMEM);
	}
	cv_init(&krp->krp_cv, "crykdev");
	mutex_init(&krp->krp_lock, MUTEX_DEFAULT, IPL_NONE);
	krp->krp_op = op;
	krp->krp_iparams = iparams;
	krp->krp_oparams = oparams;

	for (i = 0; i < iparams + oparams; i++) {
		struct crparam *kp = &krp->krp_param[i];

		kp->crp_nbits = param[i].crp_nbits;
		size = cryptodev_param_size(kp);
		if (size == 0)
			continue;
		/* A driver need not fill all of an output parameter. */
		kp->crp_p = kmem_zalloc(size, KM_SLEEP);
		if (i >= iparams)
			continue;
		error = copyin(param[i].crp_p, kp->crp_p, size);
		if (error) {
			cryptodev_krp_free(krp);
			return error;
		}
	}

	*krpp = krp;
	return 0;
}

/* Copy out the results of a key operation. */
static int
cryptodev_kcopyout(const struct cryptkop *krp, const struct crparam *param)
{
	size_t i, size;
	int error;

	for (i = krp->krp_iparams; i < krp->krp_iparams + krp->krp_oparams;
	    i++) {
		size = cryptodev_param_size(&krp->krp_param[i]);
		if (size == 0)
			continue;
		error = copyout(krp->krp_param[i].crp_p, param[i].crp_p, size);
		if (error) {
			DPRINTF("copyout oparam %zu failed, error=%d\n",
			    i - krp->krp_iparams, error);
			return error;
		}
	}
	return 0;
}

static int
cryptodev_key(struct crypt_kop *kop)
{
	struct cryptkop *krp;
	int error;

	error = cryptodev_kgetreq(kop->crk_op, kop->crk_iparams,
	    kop->crk_oparams, kop->crk_param, &krp);
	if (error)
		return error;
	krp->krp_callback = cryptodevkey_cb;

	crypto_kdispatch(krp);

	mutex_enter(&krp->krp_lock);
	while (!(krp->krp_devflags & CRYPTODEV_F_RET)) {
		cv_wait(&krp->krp_cv, &krp->krp_lock);	/* XXX cv_wait_sig? */
	}
	mutex_exit(&krp->krp_lock);

	kop->crk_status = krp->krp_status;
	error = krp->krp_status;
	if (error == 0)
		error = cryptodev_kcopyout(krp, kop->crk_param);
	cryptodev_krp_free(krp);
	DPRINTF("error=0x%08x\n", error);
	return error;
}

/* ARGSUSED */
static int
cryptof_close(struct file *fp)
{
	struct fcrypt *fcr = fp->f_fcrypt;

	fp->f_fcrypt = NULL;
	fcrypt_dtor(fcr);
	crypto_refcount_put();
	return 0;
}

/* needed for compatibility module */
struct	csession *
cryptodev_cse_find(struct fcrypt *fcr, uint32_t ses)
{
	return cse_find(fcr, ses);
}

/* needed for compatibility module */
void
cryptodev_cse_free(struct csession *cse)
{
	cse_free(cse);
}

static struct csession *
cse_find(struct fcrypt *fcr, uint32_t ses)
{
	struct csession *cse, *cnext;

	mutex_enter(&fcr->lock);
	TAILQ_FOREACH_SAFE(cse, &fcr->csessions, next, cnext)
		if (cse->ses == ses) {
			if (atomic_inc_uint_nv(&cse->refcnt) == UINT_MAX) {
				atomic_dec_uint(&cse->refcnt);
				cse = NULL;
			}
			mutex_exit(&fcr->lock);
			return cse;
		}
	mutex_exit(&fcr->lock);

	return NULL;
}

static int
cse_delete(struct fcrypt *fcr, uint32_t ses)
{
	struct csession *cse;

	mutex_enter(&fcr->lock);
	TAILQ_FOREACH(cse, &fcr->csessions, next) {
		if (cse->ses == ses)
			break;
	}
	if (cse == NULL) {
		mutex_exit(&fcr->lock);
		return SET_ERROR(EINVAL);
	}
	if (atomic_load_relaxed(&cse->refcnt) != 1) {
		mutex_exit(&fcr->lock);
		return SET_ERROR(EBUSY);
	}
	TAILQ_REMOVE(&fcr->csessions, cse, next);
	mutex_exit(&fcr->lock);

	/* The callbacks take fcr->lock: don't call the driver with it. */
	cse_free(cse);
	return 0;
}

/*
 * Once a session is on the list, another thread can delete it: return its
 * number from here.
 */
static bool
cse_add(struct fcrypt *fcr, struct csession *cse, uint32_t *sesp)
{
	mutex_enter(&fcr->lock);
	/* don't let session ID wrap! */
	if (fcr->sesn + 1 == 0) {
		mutex_exit(&fcr->lock);
		return false;
	}
	*sesp = cse->ses = fcr->sesn++;
	TAILQ_INSERT_TAIL(&fcr->csessions, cse, next);
	mutex_exit(&fcr->lock);
	return true;
}

static bool
cse_create(struct fcrypt *fcr, uint64_t sid, void *key, uint64_t keylen,
    void *mackey, uint64_t mackeylen, uint32_t cipher, uint32_t mac,
    uint32_t comp_alg, const struct enc_xform *txform,
    const struct auth_hash *thash, const struct comp_algo *tcomp,
    uint32_t *sesp)
{
	struct csession *cse;

	cse = pool_get(&csepl, PR_WAITOK);
	cse->key = key;
	mutex_init(&cse->lock, MUTEX_DEFAULT, IPL_NONE);
	cse->refcnt = 1;
	cse->keylen = keylen/8;
	cse->mackey = mackey;
	cse->mackeylen = mackeylen/8;
	cse->sid = sid;
	cse->cipher = cipher;
	cse->mac = mac;
	cse->comp_alg = comp_alg;
	cse->txform = txform;
	cse->thash = thash;
	cse->tcomp = tcomp;
	if (cse_add(fcr, cse, sesp))
		return true;

	mutex_destroy(&cse->lock);
	pool_put(&csepl, cse);
	return false;
}

static void
cse_free(struct csession *cse)
{

	DPRINTF("destroying %p %d\n", cse, atomic_load_relaxed(&cse->refcnt));
	membar_release();
	if (atomic_dec_uint_nv(&cse->refcnt) > 0)
		return;
	membar_acquire();
	mutex_destroy(&cse->lock);
	crypto_freesession(cse->sid);
	if (cse->key) {
		explicit_memset(cse->key, 0, cse->keylen);
		free(cse->key, M_XDATA);
	}
	if (cse->mackey) {
		explicit_memset(cse->mackey, 0, cse->mackeylen);
		free(cse->mackey, M_XDATA);
	}
	pool_put(&csepl, cse);
}

static int
cryptoopen(dev_t dev, int flag, int mode,
    struct lwp *l)
{
	file_t *fp;
        struct fcrypt *fcr;
        int fd, error;

	if (crypto_usercrypto == 0)
		return SET_ERROR(ENXIO);

	if ((error = crypto_refcount_get()) != 0)
		return error;

	if ((error = fd_allocfile(&fp, &fd)) != 0) {
		crypto_refcount_put();
		return error;
	}

	fcr = fcrypt_ctor();
	error = fd_clone(fp, fd, flag, &cryptofops, fcr);
	KASSERTMSG(error == EMOVEFD, "error=%d", error);
	return error;
}

static int
cryptoread(dev_t dev, struct uio *uio, int ioflag)
{
	return SET_ERROR(EIO);
}

static int
cryptowrite(dev_t dev, struct uio *uio, int ioflag)
{
	return SET_ERROR(EIO);
}

int
cryptoselect(dev_t dev, int rw, struct lwp *l)
{
	return 0;
}

/*static*/
struct cdevsw crypto_cdevsw = {
	.d_open = cryptoopen,
	.d_close = noclose,
	.d_read = cryptoread,
	.d_write = cryptowrite,
	.d_ioctl = noioctl,
	.d_stop = nostop,
	.d_tty = notty,
	.d_poll = cryptoselect /*nopoll*/,
	.d_mmap = nommap,
	.d_kqfilter = nokqfilter,
	.d_discard = nodiscard,
	.d_flag = D_OTHER
};

/*
 * Start one asynchronous request.
 */
static int
cryptodev_mop1(struct fcrypt *fcr, struct crypt_n_op *cnop)
{
	struct cryptop *crp;
	struct csession *cse;
	size_t iov_len;
	int error;

	cse = cse_find(fcr, cnop->ses);
	if (cse == NULL) {
		DPRINTF("cse_find failed %#x\n", cnop->ses);
		return SET_ERROR(EINVAL);
	}

	if (cnop->len > CRYPTOP_IOV_MAX || cnop->dst_len > CRYPTOP_IOV_MAX ||
	    !cryptodev_len_ok(cse, cnop->len, cnop->iv) ||
	    (cse->txform == NULL && cse->thash == NULL && cse->tcomp == NULL)) {
		cse_free(cse);
		return SET_ERROR(EINVAL);
	}

	/* sanitize */
	if (cnop->len <= 0) {
		cse_free(cse);
		return SET_ERROR(ENOMEM);
	}

	crp = crypto_getreq((cse->txform != NULL) + (cse->thash != NULL) +
	    (cse->tcomp != NULL));
	if (crp == NULL) {
		cse_free(cse);
		return SET_ERROR(ENOMEM);
	}

	/* need a larger iov to deal with decompress? */
	iov_len = cnop->len;
	if (cse->tcomp && cnop->dst_len > iov_len)
		iov_len = cnop->dst_len;

	/* From here on cryptodev_crp_free() frees all, also cse. */
	cod_ctor(&crp->cod, cse, iov_len);

	error = cryptodev_fill(crp, cse, cnop->op, cnop->flags, cnop->len,
	    cnop->src, cnop->iv, cnop->mac);
	if (error) {
		cryptodev_crp_free(crp);
		return SET_ERROR(EINVAL);
	}

	crp->crp_callback = cryptodev_mcb;
	crp->fcrp = fcr;
	crp->dst = cnop->dst;
	crp->len = cnop->len;	/* input len, iov may be larger */
	crp->mac = cnop->mac;
	crp->crp_usropaque = cnop->opaque;

	error = cryptodev_start(fcr, cryptodev_crp_size(crp));
	if (error) {
		cryptodev_crp_free(crp);
		return error;
	}

	cnop->reqid = atomic_inc_32_nv(&fcr->requestid);
	crp->crp_reqid = cnop->reqid;
	crypto_dispatch(crp);	/* now it belongs to the callback */
	return 0;
}

int
cryptodev_mop(struct fcrypt *fcr, struct crypt_n_op *cnop, size_t count,
    struct lwp *l)
{
	size_t req;

	for (req = 0; req < count; req++) {
		cnop[req].status = cryptodev_mop1(fcr, &cnop[req]);
		DPRINTF("%zu status %d\n", req, cnop[req].status);
	}
	return 0;
}

/*
 * Start one asynchronous key operation.
 */
static int
cryptodev_mkey1(struct fcrypt *fcr, struct crypt_n_kop *kop)
{
	struct cryptkop *krp;
	int error;

	error = cryptodev_kgetreq(kop->crk_op, kop->crk_iparams,
	    kop->crk_oparams, kop->crk_param, &krp);
	if (error)
		return error;
	krp->krp_callback = cryptodevkey_mcb;
	krp->fcrp = fcr;
	krp->krp_usropaque = kop->crk_opaque;
	memcpy(krp->crk_param, kop->crk_param, sizeof(krp->crk_param));

	error = cryptodev_start(fcr, cryptodev_krp_size(krp));
	if (error) {
		cryptodev_krp_free(krp);
		return error;
	}

	kop->crk_reqid = atomic_inc_32_nv(&fcr->requestid);
	krp->krp_reqid = kop->crk_reqid;
	crypto_kdispatch(krp);	/* now it belongs to the callback */
	return 0;
}

static int
cryptodev_mkey(struct fcrypt *fcr, struct crypt_n_kop *kop, size_t count)
{
	size_t req;

	for (req = 0; req < count; req++)
		kop[req].crk_status = cryptodev_mkey1(fcr, &kop[req]);
	return 0;
}

int
cryptodev_session(struct fcrypt *fcr, struct session_op *sop)
{
	struct cryptoini cria, crie;
	struct cryptoini cric;		/* compressor */
	struct cryptoini *crihead = NULL;
	const struct enc_xform *txform = NULL;
	const struct auth_hash *thash = NULL;
	const struct comp_algo *tcomp = NULL;
	uint64_t sid;
	int error = 0;

	DPRINTF("cipher=%d, mac=%d\n", sop->cipher, sop->mac);

	/* XXX there must be a way to not embed the list of xforms here */
	switch (sop->cipher) {
	case 0:
		break;
	case CRYPTO_DES_CBC:
		txform = &enc_xform_des;
		break;
	case CRYPTO_3DES_CBC:
		txform = &enc_xform_3des;
		break;
	case CRYPTO_BLF_CBC:
		txform = &enc_xform_blf;
		break;
	case CRYPTO_CAST_CBC:
		txform = &enc_xform_cast5;
		break;
	case CRYPTO_SKIPJACK_CBC:
		txform = &enc_xform_skipjack;
		break;
	case CRYPTO_AES_CBC:
		txform = &enc_xform_aes;
		break;
	case CRYPTO_CAMELLIA_CBC:
		txform = &enc_xform_camellia;
		break;
	case CRYPTO_AES_CTR:
		txform = &enc_xform_aes_ctr;
		break;
	case CRYPTO_AES_GCM_16:
		txform = &enc_xform_aes_gcm;
		break;
	case CRYPTO_AES_GMAC:
		txform = &enc_xform_aes_gmac;
		break;
	case CRYPTO_NULL_CBC:
		txform = &enc_xform_null;
		break;
	case CRYPTO_ARC4:
		txform = &enc_xform_arc4;
		break;
	default:
		DPRINTF("Invalid cipher %d\n", sop->cipher);
		return SET_ERROR(EINVAL);
	}

	switch (sop->comp_alg) {
	case 0:
		break;
	case CRYPTO_DEFLATE_COMP:
		tcomp = &comp_algo_deflate;
		break;
	case CRYPTO_GZIP_COMP:
		tcomp = &comp_algo_gzip;
		DPRINTF("tcomp for GZIP\n");
		break;
	default:
		DPRINTF("Invalid compression alg %d\n", sop->comp_alg);
		return SET_ERROR(EINVAL);
	}

	switch (sop->mac) {
	case 0:
		break;
	case CRYPTO_MD5_HMAC:
		thash = &auth_hash_hmac_md5;
		break;
	case CRYPTO_SHA1_HMAC:
		thash = &auth_hash_hmac_sha1;
		break;
	case CRYPTO_MD5_HMAC_96:
		thash = &auth_hash_hmac_md5_96;
		break;
	case CRYPTO_SHA1_HMAC_96:
		thash = &auth_hash_hmac_sha1_96;
		break;
	case CRYPTO_SHA2_HMAC:
		/* XXX switching on key length seems questionable */
		if (sop->mackeylen == auth_hash_hmac_sha2_256.keysize) {
			thash = &auth_hash_hmac_sha2_256;
		} else if (sop->mackeylen == auth_hash_hmac_sha2_384.keysize) {
			thash = &auth_hash_hmac_sha2_384;
		} else if (sop->mackeylen == auth_hash_hmac_sha2_512.keysize) {
			thash = &auth_hash_hmac_sha2_512;
		} else {
			DPRINTF("Invalid mackeylen %d\n", sop->mackeylen);
			return SET_ERROR(EINVAL);
		}
		break;
	case CRYPTO_SHA2_384_HMAC:
		thash = &auth_hash_hmac_sha2_384;
		break;
	case CRYPTO_SHA2_512_HMAC:
		thash = &auth_hash_hmac_sha2_512;
		break;
	case CRYPTO_RIPEMD160_HMAC:
		thash = &auth_hash_hmac_ripemd_160;
		break;
	case CRYPTO_RIPEMD160_HMAC_96:
		thash = &auth_hash_hmac_ripemd_160_96;
		break;
	case CRYPTO_MD5:
		thash = &auth_hash_md5;
		break;
	case CRYPTO_SHA1:
		thash = &auth_hash_sha1;
		break;
	case CRYPTO_AES_XCBC_MAC_96:
		thash = &auth_hash_aes_xcbc_mac_96;
		break;
	case CRYPTO_AES_128_GMAC:
		thash = &auth_hash_gmac_aes_128;
		break;
	case CRYPTO_AES_192_GMAC:
		thash = &auth_hash_gmac_aes_192;
		break;
	case CRYPTO_AES_256_GMAC:
		thash = &auth_hash_gmac_aes_256;
		break;
	case CRYPTO_NULL_HMAC:
		thash = &auth_hash_null;
		break;
	default:
		DPRINTF("Invalid mac %d\n", sop->mac);
		return SET_ERROR(EINVAL);
	}

	memset(&crie, 0, sizeof(crie));
	memset(&cria, 0, sizeof(cria));
	memset(&cric, 0, sizeof(cric));

	if (tcomp) {
		cric.cri_alg = tcomp->type;
		cric.cri_klen = 0;
		DPRINTF("tcomp->type = %d\n", tcomp->type);

		crihead = &cric;
		if (txform) {
			cric.cri_next = &crie;
		} else if (thash) {
			cric.cri_next = &cria;
		}
	}

	if (txform) {
		crie.cri_alg = txform->type;
		crie.cri_klen = sop->keylen * 8;
		if (sop->keylen > txform->maxkey ||
		    sop->keylen < txform->minkey) {
			DPRINTF("keylen %d not in [%d,%d]\n",
			    sop->keylen, txform->minkey, txform->maxkey);
			error = SET_ERROR(EINVAL);
			goto bail;
		}

		crie.cri_key = malloc(crie.cri_klen / 8, M_XDATA, M_WAITOK);
		if ((error = copyin(sop->key, crie.cri_key, crie.cri_klen / 8)))
			goto bail;
		if (!crihead) {
			crihead = &crie;
		}
		if (thash)
			crie.cri_next = &cria;
	}

	if (thash) {
		cria.cri_alg = thash->type;
		cria.cri_klen = sop->mackeylen * 8;
		if (sop->mackeylen != thash->keysize) {
			DPRINTF("mackeylen %d != keysize %d\n",
			    sop->mackeylen, thash->keysize);
			error = SET_ERROR(EINVAL);
			goto bail;
		}
		if (cria.cri_klen) {
			cria.cri_key = malloc(cria.cri_klen / 8, M_XDATA,
			    M_WAITOK);
			if ((error = copyin(sop->mackey, cria.cri_key,
			    cria.cri_klen / 8))) {
				goto bail;
			}
		}
		if (!crihead) {
			crihead = &cria;
		}
	}

	error = crypto_newsession(&sid, crihead, crypto_devallowsoft);
	if (!error) {
		DPRINTF("got session %d\n", (uint32_t)sid);
		if (!cse_create(fcr, sid, crie.cri_key, crie.cri_klen,
		    cria.cri_key, cria.cri_klen, (txform ? sop->cipher : 0),
		    sop->mac, (tcomp ? sop->comp_alg : 0), txform, thash,
		    tcomp, &sop->ses)) {
			DPRINTF("csecreate failed\n");
			crypto_freesession(sid);
			error = SET_ERROR(EINVAL);
		}
	} else {
		DPRINTF("SIOCSESSION violates kernel parameters %d\n", error);
	}
bail:
	if (error) {
		if (crie.cri_key) {
			explicit_memset(crie.cri_key, 0, crie.cri_klen / 8);
			free(crie.cri_key, M_XDATA);
		}
		if (cria.cri_key) {
			explicit_memset(cria.cri_key, 0, cria.cri_klen / 8);
			free(cria.cri_key, M_XDATA);
		}
	}
	return error;
}

int
cryptodev_msession(struct fcrypt *fcr, struct session_n_op *sn_ops,
    size_t count)
{
	size_t i;

	for (i = 0; i < count; i++, sn_ops++) {
		struct session_op s_op;
		s_op.cipher =		sn_ops->cipher;
		s_op.mac =		sn_ops->mac;
		s_op.comp_alg =		sn_ops->comp_alg;
		s_op.keylen =		sn_ops->keylen;
		s_op.key =		sn_ops->key;
		s_op.mackeylen =	sn_ops->mackeylen;
		s_op.mackey =		sn_ops->mackey;
		s_op.ses =		~0;

		sn_ops->status = cryptodev_session(fcr, &s_op);
		if (sn_ops->status) {
			DPRINTF("%zu: create failed %d\n", i, sn_ops->status);
		}
		sn_ops->ses =		s_op.ses;
	}

	return 0;
}

static void
cryptodev_msessionfin(struct fcrypt *fcr, size_t count, uint32_t *sesid)
{
	for (size_t req = 0; req < count; req++) {
		// XXX: What to do if busy?
		cse_delete(fcr, sesid[req]);
	}
}

/*
 * Copy out the result of a request that is off its queue, and free it.
 */
static void
cryptodev_crp_result(struct cryptop *crp, struct crypt_result *res)
{
	struct cryptop_data *cod = &crp->cod;
	int error = crp->crp_etype;

	if (error == 0 && crp->dst)
		error = copyout(cod->uio.uio_iov[0].iov_base, crp->dst,
		    crp->len);
	if (error == 0 && crp->mac)
		error = copyout(crp->crp_mac, crp->mac,
		    cod->cse->thash->authsize);

	res->reqid = crp->crp_reqid;
	res->opaque = crp->crp_usropaque;
	res->status = error;
	cryptodev_crp_free(crp);
}

static void
cryptodev_krp_result(struct cryptkop *krp, struct crypt_result *res)
{
	int error = krp->krp_status;

	if (error == 0)
		error = cryptodev_kcopyout(krp, krp->crk_param);

	res->reqid = krp->krp_reqid;
	res->opaque = krp->krp_usropaque;
	res->status = error;
	cryptodev_krp_free(krp);
}

/*
 * Collect as many completed requests as are available, but at most count.
 * Return the number of requests.
 *
 * We do not know which kind of request the user waits for, so take them
 * from both queues in turn.
 */
static size_t
cryptodev_getmstatus(struct fcrypt *fcr, struct crypt_result *crypt_res,
    size_t count)
{
	struct cryptop *crp;
	struct cryptkop *krp;
	size_t req = 0;

	while (req < count) {
		krp = NULL;
		mutex_enter(&fcr->lock);
		crp = TAILQ_FIRST(&fcr->crp_ret_mq);
		if (crp != NULL)
			cryptodev_crp_dequeue(fcr, crp);
		if (crp == NULL || req + 1 < count) {
			krp = TAILQ_FIRST(&fcr->crp_ret_mkq);
			if (krp != NULL)
				cryptodev_krp_dequeue(fcr, krp);
		}
		mutex_exit(&fcr->lock);

		if (crp == NULL && krp == NULL)
			break;
		if (crp != NULL)
			cryptodev_crp_result(crp, &crypt_res[req++]);
		if (krp != NULL)
			cryptodev_krp_result(krp, &crypt_res[req++]);
	}

	return req;
}

/*
 * Collect the request with the number crypt_res->reqid.
 */
static int
cryptodev_getstatus(struct fcrypt *fcr, struct crypt_result *crypt_res)
{
	struct cryptop *crp;
	struct cryptkop *krp = NULL;

	/* We do not know which kind of request it is: look at both queues. */
	mutex_enter(&fcr->lock);
	TAILQ_FOREACH(crp, &fcr->crp_ret_mq, crp_next) {
		if (crp->crp_reqid == crypt_res->reqid) {
			cryptodev_crp_dequeue(fcr, crp);
			break;
		}
	}
	if (crp == NULL) {
		TAILQ_FOREACH(krp, &fcr->crp_ret_mkq, krp_next) {
			if (krp->krp_reqid == crypt_res->reqid) {
				cryptodev_krp_dequeue(fcr, krp);
				break;
			}
		}
	}
	mutex_exit(&fcr->lock);

	if (crp != NULL)
		cryptodev_crp_result(crp, crypt_res);
	else if (krp != NULL)
		cryptodev_krp_result(krp, crypt_res);
	else
		return SET_ERROR(EINPROGRESS);
	return 0;
}

static int
cryptof_stat(struct file *fp, struct stat *st)
{
	struct fcrypt *fcr = fp->f_fcrypt;

	(void)memset(st, 0, sizeof(*st));

	mutex_enter(&fcr->lock);
	st->st_dev = makedev(cdevsw_lookup_major(&crypto_cdevsw), fcr->sesn);
	st->st_atimespec = fcr->atime;
	st->st_mtimespec = fcr->mtime;
	st->st_ctimespec = st->st_birthtimespec = fcr->btime;
	st->st_uid = kauth_cred_geteuid(fp->f_cred);
	st->st_gid = kauth_cred_getegid(fp->f_cred);
	mutex_exit(&fcr->lock);

	return 0;
}

static int
cryptof_poll(struct file *fp, int events)
{
	struct fcrypt *fcr = fp->f_fcrypt;
	int revents = 0;

	if (!(events & (POLLIN | POLLRDNORM))) {
		/* only support read and POLLIN */
		return 0;
	}

	mutex_enter(&fcr->lock);
	if (TAILQ_EMPTY(&fcr->crp_ret_mq) && TAILQ_EMPTY(&fcr->crp_ret_mkq)) {
		/* no completed requests pending, save the poll for later */
		selrecord(curlwp, &fcr->sinfo);
	} else {
		/* let the app(s) know that there are completed requests */
		revents = events & (POLLIN | POLLRDNORM);
	}
	mutex_exit(&fcr->lock);

	return revents;
}

static void
cryptodev_init(void)
{

	mutex_init(&cryptodev_mtx, MUTEX_DEFAULT, IPL_NONE);

	pool_init(&fcrpl, sizeof(struct fcrypt), 0, 0, 0, "fcrpl",
	    NULL, IPL_NONE);
	pool_init(&csepl, sizeof(struct csession), 0, 0, 0, "csepl",
	    NULL, IPL_NONE);

	/*
	 * Preallocate space for 64 users, with 5 sessions each.
	 * (consider that a TLS protocol session requires at least
	 * 3DES, MD5, and SHA1 (both hashes are used in the PRF) for
	 * the negotiation, plus HMAC_SHA1 for the actual SSL records,
	 * consuming one session here for each algorithm.
	 */
	pool_prime(&fcrpl, 64);
	pool_prime(&csepl, 64 * 5);
}

static void
cryptodev_fini(void)
{

	KASSERTMSG(crypto_refcount == 0,
	    "crypto_refcount=%d", crypto_refcount);

	pool_destroy(&csepl);
	pool_destroy(&fcrpl);

	mutex_destroy(&cryptodev_mtx);
}

/*
 * Pseudo-device initialization routine for /dev/crypto
 */
void
cryptoattach(int num)
{
#ifndef _MODULE
	crypto_init();
	cryptodev_init();
#endif
}

MODULE(MODULE_CLASS_DRIVER, crypto, "opencrypto");

static int
crypto_modcmd(modcmd_t cmd, void *arg)
{
#ifdef _MODULE
	int error = 0;
	devmajor_t cmajor = NODEVMAJOR, bmajor = NODEVMAJOR;
#endif

	switch (cmd) {
	case MODULE_CMD_INIT:
#ifdef _MODULE
		cryptodev_init();
		error = devsw_attach("crypto", NULL, &bmajor,
		    &crypto_cdevsw, &cmajor);
		if (error) {
			aprint_error("crypto: unable to register devsw,"
			    " error %d\n", error);
			cryptodev_fini();
			return error;
		}
#endif
		return 0;
	case MODULE_CMD_FINI:
		/*
		 * Can't unload safely because there is no way to wait
		 * for all files with a given struct fileops to be
		 * closed.
		 */
		return SET_ERROR(ENOTTY);

		mutex_enter(&cryptodev_mtx);
		if (crypto_refcount != 0) {
			mutex_exit(&cryptodev_mtx);
			return SET_ERROR(EBUSY);
		}
		crypto_detaching = true;
		mutex_exit(&cryptodev_mtx);
		devsw_detach(NULL, &crypto_cdevsw);
		cryptodev_fini();
		return 0;
	default:
		return SET_ERROR(ENOTTY);
	}
}
