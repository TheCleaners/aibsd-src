/*	$NetBSD$	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors
 * Copyright (c) 2025 Klara, Inc.
 */

/*
 * inotify(2): report what happens to files and to the names in
 * directories.
 *
 * An inotify descriptor (struct inotify_softc) has a set of watches and
 * a queue of events.  A watch (struct inotify_watch) ties a descriptor
 * to a vnode.  It is in two places: in the tree of its descriptor, by
 * number, and on the list of the vnode's vnode_klist, which layered
 * vnodes share with the vnode below them, so that a file is watched
 * whichever way it is reached.
 *
 * Events come from the vnode operations (vnode_if.sh) after one unlocked
 * test of vk_interest:
 *
 *	VK_INOTIFY		there are watches on the list
 *	VK_INOTIFY_PARENT	a directory with a name of this vnode is
 *				watched, or was: names are in the name
 *				cache, see cache_inotify_parents()
 *	VK_INOTIFY_NAMES	a directory that is or was watched: the
 *				name cache keeps a name that is looked up
 *				in order to remove it, and the removal
 *				purges it
 *
 * Locks, in the order they are taken:
 *
 *	vnode lock
 *	vi_nc_lock of a directory
 *	vi_nc_listlock of a vnode
 *	v_interlock		the list of watches, vk_interest, w_mask,
 *				w_linked
 *	is_lock			the tree, w_active, w_mask, the queue
 *
 * Who frees a watch: whoever takes it out of the tree (w_active becomes
 * false), and that happens once.  The kernel does so when a watch is
 * used up (IN_ONESHOT), and when the file, or its place in the file
 * system, is gone; inotify_rm_watch() and the last close of the
 * descriptor do.  The owner makes sure that the watch is off the list of
 * the vnode, releases the vnode, and frees the watch.  Taking a watch
 * off the list alone, as the end of a vnode does with a watch that
 * somebody else is about to free, gives no right to it.
 *
 * Reporting an event never sleeps for memory and never does I/O.  When
 * there is no memory for an event, or no room in the queue, the queue
 * gets the overflow record that is part of the descriptor.  The vnode of
 * a used up watch is released with vrele_async(), after all locks taken
 * here are released.
 *
 * tests/models/vfs/InotifyWatch.tla is a model of the above.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>

#include <sys/atomic.h>
#include <sys/condvar.h>
#include <sys/event.h>
#include <sys/fcntl.h>
#include <sys/file.h>
#include <sys/filedesc.h>
#include <sys/filio.h>
#include <sys/inotify.h>
#include <sys/kauth.h>
#include <sys/kmem.h>
#include <sys/mount.h>
#include <sys/mutex.h>
#include <sys/namei.h>
#include <sys/poll.h>
#include <sys/proc.h>
#include <sys/queue.h>
#include <sys/rbtree.h>
#include <sys/sdt.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/syscallargs.h>
#include <sys/sysctl.h>
#include <sys/systm.h>
#include <sys/uidinfo.h>
#include <sys/uio.h>
#include <sys/vnode_impl.h>

struct inotify_record {
	STAILQ_ENTRY(inotify_record) ir_link;
	struct inotify_event	ir_ev;		/* the name follows */
};

struct inotify_softc {
	kmutex_t		is_lock;
	kcondvar_t		is_cv;		/* readers */
	struct selinfo		is_sel;
	STAILQ_HEAD(, inotify_record) is_pending;
	bool			is_overflowed;	/* it is in the queue */
	u_int			is_restarts;	/* calls of fo_restart */
	u_int			is_npending;	/* events in the queue */
	size_t			is_nbpending;	/* and their size */
	rb_tree_t		is_watches;
	int			is_nextwd;
	u_int			is_refcnt;	/* the file, and each watch */
	uid_t			is_uid;		/* who is charged */
	uint64_t		is_ino;
	struct timespec		is_btime;

	/* For lack of anything else.  Last, since a name can follow.  */
	struct inotify_record	is_overflow;
};

struct inotify_watch {
	struct inotify_softc	*w_sc;
	struct vnode		*w_vp;		/* referenced */
	int			w_wd;
	uint32_t		w_mask;
	bool			w_active;	/* in the tree */
	bool			w_linked;	/* on the vnode's list */
	rb_node_t		w_node;
	LIST_ENTRY(inotify_watch) w_vlink;
	struct inotify_watch	*w_dead;	/* to be freed by this LWP */
};

/* The largest event: what a program should provide a buffer for. */
#define	INOTIFY_EVENT_MAX						\
	(sizeof(struct inotify_event) + _IN_NAMESIZE(NAME_MAX))

/*
 * Limits.  A watch keeps a vnode in memory, so the defaults for their
 * number, used while the variable is 0, follow the number of vnodes.
 */
static int	inotify_max_queued_events = 16384;
static int	inotify_max_user_instances = 256;
static int	inotify_max_user_watches;
static int	inotify_max_watches;
static int	inotify_coalesce = 1;

static u_int	inotify_nwatches;
static u_long	inotify_event_drops;
static uint32_t	inotify_cookie;
static volatile u_int inotify_lastino;

static const struct fileops inotify_fileops;

static int
inotify_watch_compare_key(void *ctx, const void *n, const void *key)
{
	const struct inotify_watch *w = n;
	const int wd = *(const int *)key;

	return (w->w_wd > wd) - (w->w_wd < wd);
}

static int
inotify_watch_compare_nodes(void *ctx, const void *n1, const void *n2)
{
	const struct inotify_watch *w2 = n2;

	return inotify_watch_compare_key(ctx, n1, &w2->w_wd);
}

static const rb_tree_ops_t inotify_watch_ops = {
	.rbto_compare_nodes = inotify_watch_compare_nodes,
	.rbto_compare_key = inotify_watch_compare_key,
	.rbto_node_offset = offsetof(struct inotify_watch, w_node),
	.rbto_context = NULL,
};

static int
inotify_user_watches_limit(void)
{
	const int limit = atomic_load_relaxed(&inotify_max_user_watches);

	return limit != 0 ? limit : desiredvnodes / 3;
}

static int
inotify_watches_limit(void)
{
	const int limit = atomic_load_relaxed(&inotify_max_watches);

	return limit != 0 ? limit : desiredvnodes / 2;
}

/*
 * The descriptor.
 */

static struct inotify_softc *
inotify_create(uid_t uid)
{
	struct inotify_softc *sc;

	sc = kmem_zalloc(sizeof(*sc), KM_SLEEP);
	mutex_init(&sc->is_lock, MUTEX_DEFAULT, IPL_NONE);
	cv_init(&sc->is_cv, "inotify");
	selinit(&sc->is_sel);
	STAILQ_INIT(&sc->is_pending);
	sc->is_overflow.ir_ev.wd = -1;
	sc->is_overflow.ir_ev.mask = IN_Q_OVERFLOW;
	rb_tree_init(&sc->is_watches, &inotify_watch_ops);
	sc->is_nextwd = 1;		/* programs take 0 for an error */
	sc->is_refcnt = 1;
	sc->is_uid = uid;
	sc->is_ino = atomic_inc_uint_nv(&inotify_lastino);
	getnanotime(&sc->is_btime);

	return sc;
}

/*
 * Drop a reference: the file's, or that of a watch.
 */
static void
inotify_rele(struct inotify_softc *sc)
{

	membar_release();
	if (atomic_dec_uint_nv(&sc->is_refcnt) != 0)
		return;
	membar_acquire();

	KASSERT(RB_TREE_MIN(&sc->is_watches) == NULL);
	KASSERT(STAILQ_EMPTY(&sc->is_pending));
	seldestroy(&sc->is_sel);
	cv_destroy(&sc->is_cv);
	mutex_destroy(&sc->is_lock);
	kmem_free(sc, sizeof(*sc));
}

/*
 * Events.
 */

static size_t
inotify_record_size(const struct inotify_record *rec)
{

	return offsetof(struct inotify_record, ir_ev.name[rec->ir_ev.len]);
}

static struct inotify_record *
inotify_record_alloc(int wd, uint32_t mask, uint32_t cookie, const char *name,
    size_t namelen, km_flag_t kmflag)
{
	struct inotify_record *rec;
	const size_t len = _IN_NAMESIZE(namelen);

	rec = kmem_zalloc(offsetof(struct inotify_record, ir_ev.name[len]),
	    kmflag);
	if (rec == NULL)
		return NULL;
	rec->ir_ev.wd = wd;
	rec->ir_ev.mask = mask;
	rec->ir_ev.cookie = cookie;
	rec->ir_ev.len = len;
	if (namelen != 0)
		memcpy(rec->ir_ev.name, name, namelen);
	return rec;
}

static void
inotify_record_free(struct inotify_record *rec)
{

	kmem_free(rec, inotify_record_size(rec));
}

static size_t
inotify_event_size(const struct inotify_record *rec)
{

	return sizeof(rec->ir_ev) + rec->ir_ev.len;
}

static void
inotify_enqueue(struct inotify_softc *sc, struct inotify_record *rec,
    bool head)
{

	KASSERT(mutex_owned(&sc->is_lock));

	if (head)
		STAILQ_INSERT_HEAD(&sc->is_pending, rec, ir_link);
	else
		STAILQ_INSERT_TAIL(&sc->is_pending, rec, ir_link);
	sc->is_npending++;
	sc->is_nbpending += inotify_event_size(rec);
}

static void
inotify_dequeue(struct inotify_softc *sc, struct inotify_record *rec)
{

	KASSERT(mutex_owned(&sc->is_lock));
	KASSERT(rec == STAILQ_FIRST(&sc->is_pending));

	STAILQ_REMOVE_HEAD(&sc->is_pending, ir_link);
	sc->is_npending--;
	sc->is_nbpending -= inotify_event_size(rec);
}

/*
 * There is an event in the queue.
 */
static void
inotify_wakeup(struct inotify_softc *sc)
{

	KASSERT(mutex_owned(&sc->is_lock));

	cv_broadcast(&sc->is_cv);
	selnotify(&sc->is_sel, POLLIN | POLLRDNORM, NOTE_SUBMIT);
}

/*
 * Does the event say the same as the last one in the queue?
 */
static bool
inotify_is_repeated(struct inotify_softc *sc, const struct inotify_record *rec)
{
	const struct inotify_record *last;

	last = STAILQ_LAST(&sc->is_pending, inotify_record, ir_link);
	return last != NULL &&
	    last->ir_ev.wd == rec->ir_ev.wd &&
	    last->ir_ev.mask == rec->ir_ev.mask &&
	    last->ir_ev.cookie == rec->ir_ev.cookie &&
	    last->ir_ev.len == rec->ir_ev.len &&
	    memcmp(last->ir_ev.name, rec->ir_ev.name, rec->ir_ev.len) == 0;
}

/*
 * Put an event into the queue; rec is NULL if there was no memory for it.
 *
 * An event that is dropped leaves the overflow record in the queue.  If
 * that is there already, it does for this event too: whoever reads it
 * must look at the watched files again, and that will be after now.
 */
static void
inotify_queue(struct inotify_softc *sc, struct inotify_record *rec)
{

	KASSERT(mutex_owned(&sc->is_lock));

	if (rec != NULL) {
		if (atomic_load_relaxed(&inotify_coalesce) &&
		    inotify_is_repeated(sc, rec)) {
			inotify_record_free(rec);
			return;
		}
		if (sc->is_npending >= (u_int)
		    MAX(atomic_load_relaxed(&inotify_max_queued_events), 0)) {
			inotify_record_free(rec);
			rec = NULL;
		}
	}
	if (rec == NULL) {
		atomic_inc_ulong(&inotify_event_drops);
		if (sc->is_overflowed)
			return;
		sc->is_overflowed = true;
		rec = &sc->is_overflow;
	}
	inotify_enqueue(sc, rec, false);
	inotify_wakeup(sc);
}

/*
 * Watches.
 */

/*
 * Take a watch out of the tree of its descriptor.  The caller has to
 * free it.
 */
static void
inotify_watch_deactivate(struct inotify_watch *w)
{
	struct inotify_softc * const sc = w->w_sc;

	KASSERT(mutex_owned(&sc->is_lock));
	KASSERT(w->w_active);

	rb_tree_remove_node(&sc->is_watches, w);
	w->w_active = false;
}

/*
 * Lock v_interlock of a vnode that is not locked.  A union vnode gets
 * that of its upper vnode when it gets an upper vnode; the lock it had
 * before is that of the lower vnode, which it keeps.
 */
static kmutex_t *
inotify_interlock(struct vnode *vp)
{
	kmutex_t *lock;

	for (;;) {
		lock = atomic_load_relaxed(&vp->v_interlock);
		mutex_enter(lock);
		if (__predict_true(lock == vp->v_interlock))
			return lock;
		mutex_exit(lock);
	}
}

/*
 * Take a watch off the list of its vnode.
 */
static void
inotify_watch_unlink(struct inotify_watch *w)
{
	struct vnode_klist * const vk = w->w_vp->v_klist;

	KASSERT(mutex_owned(w->w_vp->v_interlock));
	KASSERT(w->w_linked);

	LIST_REMOVE(w, w_vlink);
	w->w_linked = false;
	if (LIST_EMPTY(&vk->vk_watches)) {
		atomic_store_relaxed(&vk->vk_interest,
		    vk->vk_interest & ~VK_INOTIFY);
	}
}

/*
 * Free a watch that is in no tree and on no list, and release the vnode.
 */
static void
inotify_watch_free(struct inotify_watch *w, bool async)
{

	KASSERT(!w->w_active);
	KASSERT(!w->w_linked);

	if (async)
		vrele_async(w->w_vp);
	else
		vrele(w->w_vp);
	atomic_dec_uint(&inotify_nwatches);
	(void)chginotifywatchcnt(w->w_sc->is_uid, -1);
	inotify_rele(w->w_sc);
	kmem_free(w, sizeof(*w));
}

/*
 * Free a watch that the caller took out of the tree and that may still be
 * on the list of its vnode.
 */
static void
inotify_watch_destroy(struct inotify_watch *w)
{
	kmutex_t *lock;

	lock = inotify_interlock(w->w_vp);
	if (w->w_linked)
		inotify_watch_unlink(w);
	mutex_exit(lock);
	inotify_watch_free(w, false);
}

/*
 * Free the watches that were collected with locks held.
 */
static void
inotify_reap(struct inotify_watch *dead, bool async)
{
	struct inotify_watch *w;

	while ((w = dead) != NULL) {
		dead = w->w_dead;
		inotify_watch_free(w, async);
	}
}

/*
 * Report an event to one watch.  An event that is the last one for the
 * watch puts it on the list of dead watches, which the caller has to
 * free when it has released its locks.
 */
static void
inotify_report(struct inotify_watch *w, const char *name, size_t namelen,
    uint32_t event, uint32_t cookie, struct inotify_watch **deadp)
{
	struct inotify_softc * const sc = w->w_sc;
	struct inotify_record *rec = NULL, *ignored = NULL;
	const bool gone = (event & (IN_DELETE_SELF | IN_UNMOUNT)) != 0;
	const bool notify = (event & (w->w_mask | IN_UNMOUNT) &
	    (IN_ALL_EVENTS | IN_UNMOUNT)) != 0;
	const bool last = gone || (notify && (w->w_mask & IN_ONESHOT) != 0);

	KASSERT(mutex_owned(w->w_vp->v_interlock));
	KASSERT(w->w_linked);

	if (!notify && !gone)
		return;

	if (notify) {
		rec = inotify_record_alloc(w->w_wd, event, cookie, name,
		    namelen, KM_NOSLEEP);
	}
	if (last) {
		ignored = inotify_record_alloc(w->w_wd, IN_IGNORED, 0, NULL, 0,
		    KM_NOSLEEP);
	}

	mutex_enter(&sc->is_lock);
	if (__predict_false(!w->w_active)) {
		/* Somebody else is about to take it off the list. */
		mutex_exit(&sc->is_lock);
		if (rec != NULL)
			inotify_record_free(rec);
		if (ignored != NULL)
			inotify_record_free(ignored);
		return;
	}
	if (notify)
		inotify_queue(sc, rec);
	if (last) {
		inotify_queue(sc, ignored);
		inotify_watch_deactivate(w);
	}
	mutex_exit(&sc->is_lock);

	if (last) {
		inotify_watch_unlink(w);
		w->w_dead = *deadp;
		*deadp = w;
	}
}

/*
 * Report an event to all watches of a vnode.
 */
static void
inotify_log(struct vnode *vp, const char *name, size_t namelen,
    uint32_t event, uint32_t cookie, struct inotify_watch **deadp)
{
	struct inotify_watch *w, *next;

	mutex_enter(vp->v_interlock);
	LIST_FOREACH_SAFE(w, &vp->v_klist->vk_watches, w_vlink, next)
		inotify_report(w, name, namelen, event, cookie, deadp);
	mutex_exit(vp->v_interlock);
}

struct inotify_parent_arg {
	uint32_t		event;
	struct inotify_watch	*dead;
};

static void
inotify_log_parent(struct vnode *dvp, const char *name, size_t namelen,
    void *v)
{
	struct inotify_parent_arg * const arg = v;

	inotify_log(dvp, name, namelen, arg->event, 0, &arg->dead);
}

/*
 * Reports from the vnode operations and from file systems.
 *
 * The vnodes are locked or held by the caller as the operation has them:
 * all that is needed is that v_interlock and v_klist stay.  Names are
 * cached for the vnode that owns the vnode_klist, the lowest of a stack.
 */

/*
 * A union vnode operation calls that of the vnode below, which reports
 * what happens, except for these events.
 */
static bool
inotify_is_reported(const struct vnode *vp, uint32_t event)
{

	return vp->v_tag == VT_UNION && (event & (IN_CLOSE | IN_ACCESS)) == 0;
}

static uint32_t
inotify_isdir(const struct vnode *vp)
{

	return vp->v_type == VDIR ? IN_ISDIR : 0;
}

/*
 * Something happened to a file that is open, or that was found by a path
 * the kernel does not know any more.  Directories learn of it if the name
 * cache has a name of the file in them.
 */
void
vn_inotify(struct vnode *vp, uint32_t event)
{
	struct inotify_parent_arg arg;
	const long interest = VN_INTEREST(vp);

	/*
	 * When a terminal or a keyboard is read says too much about the
	 * person who uses it.
	 */
	if ((event & (IN_ACCESS | IN_MODIFY)) != 0 &&
	    (vp->v_type == VCHR || vp->v_type == VBLK))
		return;
	if (inotify_is_reported(vp, event))
		return;

	arg.event = event | inotify_isdir(vp);
	arg.dead = NULL;
	if ((interest & VK_INOTIFY_PARENT) != 0) {
		cache_inotify_parents(VN_KLIST_VNODE(vp), inotify_log_parent,
		    &arg);
	}
	if ((interest & VK_INOTIFY) != 0)
		inotify_log(vp, NULL, 0, arg.event, 0, &arg.dead);
	inotify_reap(arg.dead, true);
}

/*
 * Attributes are about to be set: what will there be to report?  The
 * operation may change the attributes given to it.
 */
uint32_t
vn_inotify_setattr_events(const struct vattr *vap)
{
	const bool size = vap->va_size != VNOVALSIZE;
	uint32_t events = 0;

	if (size)
		events |= IN_MODIFY;
	if (!size ||
	    vap->va_mode != (mode_t)VNOVAL ||
	    vap->va_uid != (uid_t)VNOVAL ||
	    vap->va_gid != (gid_t)VNOVAL ||
	    vap->va_flags != VNOVALFLAGS ||
	    vap->va_atime.tv_sec != VNOVAL ||
	    vap->va_mtime.tv_sec != VNOVAL)
		events |= IN_ATTRIB;
	return events;
}

/*
 * Attributes were set.
 */
void
vn_inotify_setattr(struct vnode *vp, uint32_t events)
{

	if ((events & IN_MODIFY) != 0)
		vn_inotify(vp, IN_MODIFY);
	if ((events & IN_ATTRIB) != 0)
		vn_inotify(vp, IN_ATTRIB);
}

/*
 * If a directory is watched, enter a new name into the name cache, so
 * that what happens to the file from now on is reported with it.  The
 * directory is locked.
 */
void
vn_inotify_name(struct vnode *dvp, struct vnode *vp,
    const struct componentname *cnp)
{

	if ((VN_INTEREST(dvp) & VK_INOTIFY) != 0) {
		cache_inotify_enter(VN_KLIST_VNODE(dvp), VN_KLIST_VNODE(vp),
		    cnp->cn_nameptr, cnp->cn_namelen);
	}
}

/*
 * A file was created.  The directory is locked.
 */
void
vn_inotify_create(struct vnode *dvp, struct vnode *vp,
    const struct componentname *cnp)
{
	struct inotify_watch *dead = NULL;

	if (inotify_is_reported(dvp, IN_CREATE))
		return;

	vn_inotify_name(dvp, vp, cnp);
	inotify_log(dvp, cnp->cn_nameptr, cnp->cn_namelen,
	    IN_CREATE | inotify_isdir(vp), 0, &dead);
	inotify_reap(dead, true);
}

/*
 * A file got another name.  The directory is locked.
 */
void
vn_inotify_link(struct vnode *dvp, struct vnode *vp,
    const struct componentname *cnp)
{
	struct inotify_watch *dead = NULL;

	if (inotify_is_reported(dvp, IN_CREATE))
		return;

	inotify_log(vp, NULL, 0, IN_ATTRIB, 0, &dead);
	inotify_reap(dead, true);
	vn_inotify_create(dvp, vp, cnp);
}

/*
 * A name was removed.  The directory is locked; vp is held, or NULL if
 * nobody watches it.
 */
void
vn_inotify_remove(struct vnode *dvp, struct vnode *vp,
    const struct componentname *cnp, bool isdir, nlink_t nlink)
{
	struct inotify_watch *dead = NULL;
	const uint32_t dirflag = isdir ? IN_ISDIR : 0;

	if (inotify_is_reported(dvp, IN_DELETE))
		return;

	if ((VN_INTEREST(dvp) & VK_INOTIFY_NAMES) != 0) {
		cache_purge1(VN_KLIST_VNODE(dvp), cnp->cn_nameptr,
		    cnp->cn_namelen, 0);
	}

	if (vp != NULL && !isdir)
		inotify_log(vp, NULL, 0, IN_ATTRIB, 0, &dead);
	inotify_log(dvp, cnp->cn_nameptr, cnp->cn_namelen,
	    IN_DELETE | dirflag, 0, &dead);
	if (vp != NULL && nlink == 0)
		inotify_log(vp, NULL, 0, IN_DELETE_SELF, 0, &dead);
	inotify_reap(dead, true);
}

/*
 * The events of a rename.  tvp is NULL if the new name was not in use.
 */
static void
inotify_log_rename(struct vnode *fdvp, struct vnode *fvp,
    const struct componentname *fcnp, struct vnode *tdvp, struct vnode *tvp,
    const struct componentname *tcnp, bool isdir, nlink_t tvp_nlink)
{
	struct inotify_watch *dead = NULL;
	const uint32_t dirflag = isdir ? IN_ISDIR : 0;
	uint32_t cookie;

	/* No cookie is 0: that is for events that have none. */
	do {
		cookie = atomic_inc_32_nv(&inotify_cookie);
	} while (__predict_false(cookie == 0));

	inotify_log(fdvp, fcnp->cn_nameptr, fcnp->cn_namelen,
	    IN_MOVED_FROM | dirflag, cookie, &dead);
	inotify_log(tdvp, tcnp->cn_nameptr, tcnp->cn_namelen,
	    IN_MOVED_TO | dirflag, cookie, &dead);
	inotify_log(fvp, NULL, 0, IN_MOVE_SELF, 0, &dead);
	if (tvp != NULL) {
		if (!isdir)
			inotify_log(tvp, NULL, 0, IN_ATTRIB, 0, &dead);
		if (tvp_nlink == 0)
			inotify_log(tvp, NULL, 0, IN_DELETE_SELF, 0, &dead);
	}
	inotify_reap(dead, true);
}

/*
 * A file was renamed.  For file systems that call this with all vnodes
 * locked, and set ctx_inotify_posted in the arguments of VOP_RENAME().
 */
void
vn_inotify_rename(struct vnode *fdvp, struct vnode *fvp,
    const struct componentname *fcnp, struct vnode *tdvp, struct vnode *tvp,
    const struct componentname *tcnp, nlink_t tvp_nlink)
{
	const long fdinterest = VN_INTEREST(fdvp);
	const long tdinterest = VN_INTEREST(tdvp);

	if (__predict_true(((fdinterest | tdinterest) &
	    (VK_INOTIFY | VK_INOTIFY_NAMES)) == 0 &&
	    (VN_INTEREST(fvp) & VK_INOTIFY) == 0 &&
	    (tvp == NULL || (VN_INTEREST(tvp) & VK_INOTIFY) == 0)))
		return;

	if ((fdinterest & VK_INOTIFY_NAMES) != 0) {
		cache_purge1(VN_KLIST_VNODE(fdvp), fcnp->cn_nameptr,
		    fcnp->cn_namelen, 0);
	}
	if ((tdinterest & VK_INOTIFY_NAMES) != 0) {
		cache_purge1(VN_KLIST_VNODE(tdvp), tcnp->cn_nameptr,
		    tcnp->cn_namelen, 0);
	}
	vn_inotify_name(tdvp, fvp, tcnp);

	inotify_log_rename(fdvp, fvp, fcnp, tdvp, tvp, tcnp,
	    fvp->v_type == VDIR, tvp_nlink);
}

/*
 * The same for the other file systems, around VOP_RENAME(), which gives
 * up the locks and references.  The vnodes are those that the caller
 * found; how many links the replaced file has left is not known, and it
 * is taken for gone, as VOP_REMOVE() does.
 */
void
vn_inotify_rename_pre(struct vn_inotify_vnodes *iv, struct vnode *fdvp,
    struct vnode *fvp, struct vnode *tdvp, struct vnode *tvp)
{

	iv->iv_fdvp = NULL;
	if (inotify_is_reported(fdvp, IN_MOVE))
		return;
	if (__predict_true(((VN_INTEREST(fdvp) | VN_INTEREST(tdvp)) &
	    (VK_INOTIFY | VK_INOTIFY_NAMES)) == 0 &&
	    (VN_INTEREST(fvp) & VK_INOTIFY) == 0 &&
	    (tvp == NULL || (VN_INTEREST(tvp) & VK_INOTIFY) == 0)))
		return;

	iv->iv_isdir = fvp->v_type == VDIR;
	iv->iv_fdvp = VN_KLIST_VNODE(fdvp);
	iv->iv_fvp = VN_KLIST_VNODE(fvp);
	iv->iv_tdvp = VN_KLIST_VNODE(tdvp);
	iv->iv_tvp = tvp == NULL ? NULL : VN_KLIST_VNODE(tvp);
	vhold(iv->iv_fdvp);
	vhold(iv->iv_fvp);
	vhold(iv->iv_tdvp);
	if (iv->iv_tvp != NULL)
		vhold(iv->iv_tvp);
}

void
vn_inotify_rename_post(struct vn_inotify_vnodes *iv,
    const struct componentname *fcnp, const struct componentname *tcnp,
    bool posted, int error)
{

	if (__predict_true(iv->iv_fdvp == NULL))
		return;

	if (error == 0 && !posted) {
		/*
		 * The directories are unlocked, so the names may mean
		 * something else already.
		 */
		cache_inotify_purge(iv->iv_fdvp, iv->iv_fvp, fcnp->cn_nameptr,
		    fcnp->cn_namelen);
		if (iv->iv_tvp != NULL && iv->iv_tvp != iv->iv_fvp) {
			cache_inotify_purge(iv->iv_tdvp, iv->iv_tvp,
			    tcnp->cn_nameptr, tcnp->cn_namelen);
		}
		/* Two names of one file: nothing moved. */
		if (iv->iv_tvp != iv->iv_fvp) {
			inotify_log_rename(iv->iv_fdvp, iv->iv_fvp, fcnp,
			    iv->iv_tdvp, iv->iv_tvp, tcnp, iv->iv_isdir, 0);
		}
	}

	holdrele(iv->iv_fdvp);
	holdrele(iv->iv_fvp);
	holdrele(iv->iv_tdvp);
	if (iv->iv_tvp != NULL)
		holdrele(iv->iv_tvp);
}

/*
 * The end of a vnode, or of a mount.
 */

/*
 * The vnode loses its file system: remove the watches that came by this
 * vnode, not those of other vnodes that share the list.  v_interlock is
 * held, and v_klist is what it was so far.  Returns the watches, for
 * vn_inotify_reap() when the lock is released.
 */
struct inotify_watch *
vn_inotify_revoke(struct vnode *vp)
{
	struct inotify_watch *w, *next, *dead = NULL;

	KASSERT(mutex_owned(vp->v_interlock));

	LIST_FOREACH_SAFE(w, &vp->v_klist->vk_watches, w_vlink, next) {
		if (w->w_vp != vp)
			continue;
		inotify_report(w, NULL, 0, IN_UNMOUNT, 0, &dead);
		/* Another LWP frees this one, but the list ends here. */
		if (w->w_linked)
			inotify_watch_unlink(w);
	}
	return dead;
}

void
vn_inotify_reap(struct inotify_watch *dead)
{

	inotify_reap(dead, false);
}

/*
 * A union vnode, which is locked, gets an upper vnode: from now on it
 * shares v_interlock and v_klist with that one, and its watches move.
 */
void
vn_inotify_relayer(struct vnode *vp, struct vnode *uppervp)
{
	kmutex_t * const oldlock = vp->v_interlock;
	kmutex_t * const newlock = uppervp->v_interlock;
	struct vnode_klist * const oldvk = vp->v_klist;
	struct vnode_klist * const newvk = uppervp->v_klist;
	struct inotify_watch *w, *next;
	long interest = 0;

	KASSERT(VOP_ISLOCKED(uppervp) == LK_EXCLUSIVE);

	/* There is no order between the two locks. */
	mutex_enter(oldlock);
	while (oldlock != newlock && !mutex_tryenter(newlock)) {
		mutex_exit(oldlock);
		yield();
		mutex_enter(oldlock);
	}

	LIST_FOREACH_SAFE(w, &oldvk->vk_watches, w_vlink, next) {
		if (w->w_vp != vp)
			continue;
		LIST_REMOVE(w, w_vlink);
		LIST_INSERT_HEAD(&newvk->vk_watches, w, w_vlink);
		interest |= VK_INOTIFY;
		if (vp->v_type == VDIR)
			interest |= VK_INOTIFY_NAMES;
	}
	if (LIST_EMPTY(&oldvk->vk_watches)) {
		atomic_store_relaxed(&oldvk->vk_interest,
		    oldvk->vk_interest & ~VK_INOTIFY);
	}
	atomic_store_relaxed(&newvk->vk_interest,
	    newvk->vk_interest | interest);

	vshareilock(vp, uppervp);
	vshareklist(vp, uppervp);
	if (oldlock != newlock)
		mutex_exit(newlock);
	mutex_exit(oldlock);

	if ((interest & VK_INOTIFY_NAMES) != 0)
		cache_inotify_children(VN_KLIST_VNODE(vp));
}

/*
 * How many of the references of a vnode are those of watches?
 */
int
vn_inotify_refs(struct vnode *vp)
{
	struct inotify_watch *w;
	kmutex_t *lock;
	int n = 0;

	if ((VN_INTEREST(vp) & VK_INOTIFY) == 0)
		return 0;

	lock = inotify_interlock(vp);
	LIST_FOREACH(w, &vp->v_klist->vk_watches, w_vlink) {
		if (w->w_vp == vp)
			n++;
	}
	mutex_exit(lock);
	return n;
}

/*
 * A file system is about to be unmounted: its vnodes will be flushed, as
 * by vflush(mp, skipvp, flags).  Watches do not keep a file system
 * mounted.  But if something else does, they stay.
 */
void
vfs_inotify_unmount(struct mount *mp, struct vnode *skipvp, int flags)
{
	struct vnode_iterator *iter;
	struct inotify_watch *dead;
	struct vnode *vp;
	kmutex_t *lock;
	bool busy = false;

	if (atomic_load_relaxed(&inotify_nwatches) == 0)
		return;

	if ((flags & FORCECLOSE) == 0) {
		vfs_vnode_iterator_init(mp, &iter);
		while (!busy &&
		    (vp = vfs_vnode_iterator_next(iter, NULL, NULL)) != NULL) {
			/* One reference is that of the iterator. */
			if (vp != skipvp &&
			    ((flags & SKIPSYSTEM) == 0 ||
			    (vp->v_vflag & VV_SYSTEM) == 0) &&
			    vrefcnt(vp) > 1 &&
			    vrefcnt(vp) > 1 + vn_inotify_refs(vp))
				busy = true;
			vrele(vp);
			preempt_point();
		}
		vfs_vnode_iterator_destroy(iter);
		if (busy)
			return;
	}

	vfs_vnode_iterator_init(mp, &iter);
	while ((vp = vfs_vnode_iterator_next(iter, NULL, NULL)) != NULL) {
		if ((VN_INTEREST(vp) & VK_INOTIFY) != 0) {
			lock = inotify_interlock(vp);
			dead = vn_inotify_revoke(vp);
			mutex_exit(lock);
			inotify_reap(dead, false);
		}
		vrele(vp);
		preempt_point();
	}
	vfs_vnode_iterator_destroy(iter);
}

/*
 * File operations.
 */

/*
 * Wait for an event.  restarts is what is_restarts was when the caller
 * came in: if it changed since, a descriptor was closed, maybe the one
 * that the caller uses.
 */
static int
inotify_wait(struct inotify_softc *sc, int fflag, u_int restarts)
{
	int error;

	KASSERT(mutex_owned(&sc->is_lock));

	if ((fflag & FNONBLOCK) != 0)
		return SET_ERROR(EAGAIN);

	error = cv_wait_sig(&sc->is_cv, &sc->is_lock);
	if (error == 0 && sc->is_restarts != restarts)
		error = ERESTART;
	return error;
}

static int
inotify_fop_read(file_t *fp, off_t *offset, struct uio *uio,
    kauth_cred_t cred, int flags)
{
	struct inotify_softc * const sc = fp->f_inotify;
	struct inotify_record *rec;
	struct inotify_event overflow;
	size_t resid;
	u_int restarts;
	bool first = true;
	int error = 0;

	mutex_enter(&sc->is_lock);
	restarts = sc->is_restarts;
	while (STAILQ_EMPTY(&sc->is_pending)) {
		error = inotify_wait(sc, fp->f_flag, restarts);
		if (error != 0) {
			mutex_exit(&sc->is_lock);
			return error;
		}
	}

	while ((rec = STAILQ_FIRST(&sc->is_pending)) != NULL) {
		if (uio->uio_resid < inotify_event_size(rec)) {
			if (first)
				error = SET_ERROR(EINVAL);
			break;
		}
		inotify_dequeue(sc, rec);
		resid = uio->uio_resid;
		if (rec == &sc->is_overflow) {
			/* From here on it is needed again. */
			sc->is_overflowed = false;
			overflow = rec->ir_ev;
			mutex_exit(&sc->is_lock);
			error = uiomove(&overflow, sizeof(overflow), uio);
			mutex_enter(&sc->is_lock);
			if (error != 0 && !sc->is_overflowed) {
				sc->is_overflowed = true;
				inotify_enqueue(sc, rec, true);
			}
		} else {
			mutex_exit(&sc->is_lock);
			error = uiomove(&rec->ir_ev, inotify_event_size(rec),
			    uio);
			if (error == 0)
				inotify_record_free(rec);
			mutex_enter(&sc->is_lock);
			if (error != 0)
				inotify_enqueue(sc, rec, true);
		}
		if (error != 0) {
			/*
			 * The event stays for the next read; other events
			 * may have been read, and they are gone.
			 */
			uio->uio_resid = resid;
			inotify_wakeup(sc);
			break;
		}
		first = false;
	}
	mutex_exit(&sc->is_lock);

	return first ? error : 0;
}

static int
inotify_fop_ioctl(file_t *fp, u_long cmd, void *data)
{
	struct inotify_softc * const sc = fp->f_inotify;

	switch (cmd) {
	case FIONBIO:
		return 0;

	case FIONREAD:
		mutex_enter(&sc->is_lock);
		*(int *)data = MIN(sc->is_nbpending, INT_MAX);
		mutex_exit(&sc->is_lock);
		return 0;

	default:
		return EPASSTHROUGH;
	}
}

static int
inotify_fop_poll(file_t *fp, int events)
{
	struct inotify_softc * const sc = fp->f_inotify;
	int revents = 0;

	if ((events & (POLLIN | POLLRDNORM)) == 0)
		return 0;

	mutex_enter(&sc->is_lock);
	if (!STAILQ_EMPTY(&sc->is_pending))
		revents = events & (POLLIN | POLLRDNORM);
	else
		selrecord(curlwp, &sc->is_sel);
	mutex_exit(&sc->is_lock);

	return revents;
}

static int
inotify_fop_stat(file_t *fp, struct stat *st)
{
	struct inotify_softc * const sc = fp->f_inotify;

	memset(st, 0, sizeof(*st));
	st->st_mode = S_IFIFO | S_IRUSR;
	st->st_nlink = 1;
	st->st_ino = sc->is_ino;
	st->st_uid = kauth_cred_geteuid(fp->f_cred);
	st->st_gid = kauth_cred_getegid(fp->f_cred);
	st->st_blksize = INOTIFY_EVENT_MAX;
	st->st_birthtimespec = st->st_ctimespec = sc->is_btime;
	st->st_atimespec = st->st_mtimespec = sc->is_btime;
	mutex_enter(&sc->is_lock);
	st->st_size = sc->is_nbpending;
	mutex_exit(&sc->is_lock);

	return 0;
}

static int
inotify_fop_close(file_t *fp)
{
	struct inotify_softc * const sc = fp->f_inotify;
	struct inotify_record *rec;
	struct inotify_watch *w;

	fp->f_inotify = NULL;

	mutex_enter(&sc->is_lock);
	while ((w = RB_TREE_MIN(&sc->is_watches)) != NULL) {
		inotify_watch_deactivate(w);
		mutex_exit(&sc->is_lock);
		inotify_watch_destroy(w);
		preempt_point();
		mutex_enter(&sc->is_lock);
	}

	/* No watch is active, so nothing comes in any more. */
	while ((rec = STAILQ_FIRST(&sc->is_pending)) != NULL) {
		inotify_dequeue(sc, rec);
		if (rec != &sc->is_overflow)
			inotify_record_free(rec);
	}
	mutex_exit(&sc->is_lock);

	(void)chginotifycnt(sc->is_uid, -1);
	inotify_rele(sc);
	return 0;
}

static void
inotify_filt_detach(struct knote *kn)
{
	struct inotify_softc * const sc = kn->kn_hook;

	mutex_enter(&sc->is_lock);
	selremove_knote(&sc->is_sel, kn);
	mutex_exit(&sc->is_lock);
}

static int
inotify_filt_read(struct knote *kn, long hint)
{
	struct inotify_softc * const sc = kn->kn_hook;
	int rv;

	if ((hint & NOTE_SUBMIT) != 0)
		KASSERT(mutex_owned(&sc->is_lock));
	else
		mutex_enter(&sc->is_lock);

	kn->kn_data = sc->is_nbpending;
	rv = kn->kn_data > 0;

	if ((hint & NOTE_SUBMIT) == 0)
		mutex_exit(&sc->is_lock);

	return rv;
}

static const struct filterops inotify_read_filtops = {
	.f_flags = FILTEROP_ISFD | FILTEROP_MPSAFE,
	.f_detach = inotify_filt_detach,
	.f_event = inotify_filt_read,
};

static int
inotify_fop_kqfilter(file_t *fp, struct knote *kn)
{
	struct inotify_softc * const sc = fp->f_inotify;

	if (kn->kn_filter != EVFILT_READ)
		return SET_ERROR(EINVAL);

	kn->kn_fop = &inotify_read_filtops;
	kn->kn_hook = sc;
	mutex_enter(&sc->is_lock);
	selrecord_knote(&sc->is_sel, kn);
	mutex_exit(&sc->is_lock);

	return 0;
}

/*
 * Another LWP closes a descriptor: let those who wait check theirs.
 */
static void
inotify_fop_restart(file_t *fp)
{
	struct inotify_softc * const sc = fp->f_inotify;

	mutex_enter(&sc->is_lock);
	sc->is_restarts++;
	cv_broadcast(&sc->is_cv);
	mutex_exit(&sc->is_lock);
}

static const struct fileops inotify_fileops = {
	.fo_name = "inotify",
	.fo_read = inotify_fop_read,
	.fo_write = fbadop_write,
	.fo_ioctl = inotify_fop_ioctl,
	.fo_fcntl = fnullop_fcntl,
	.fo_poll = inotify_fop_poll,
	.fo_stat = inotify_fop_stat,
	.fo_close = inotify_fop_close,
	.fo_kqfilter = inotify_fop_kqfilter,
	.fo_restart = inotify_fop_restart,
};

/*
 * System calls.
 */

int
do_inotify_init(struct lwp *l, int flags, register_t *retval)
{
	const uid_t uid = kauth_cred_getuid(l->l_cred);
	file_t *fp;
	int fd, error;

	if ((flags & ~(IN_NONBLOCK | IN_CLOEXEC)) != 0)
		return SET_ERROR(EINVAL);

	if (chginotifycnt(uid, 1) >
	    atomic_load_relaxed(&inotify_max_user_instances)) {
		(void)chginotifycnt(uid, -1);
		return SET_ERROR(EMFILE);
	}
	error = fd_allocfile(&fp, &fd);
	if (error != 0) {
		(void)chginotifycnt(uid, -1);
		return error;
	}

	fp->f_flag = FREAD | ((flags & IN_NONBLOCK) != 0 ? FNONBLOCK : 0);
	fp->f_type = DTYPE_INOTIFY;
	fp->f_ops = &inotify_fileops;
	fp->f_inotify = inotify_create(uid);
	fd_set_exclose(l, fd, (flags & IN_CLOEXEC) != 0);
	fd_affix(curproc, fp, fd);

	*retval = fd;
	return 0;
}

static int
inotify_getfile(int fd, file_t **fpp)
{
	file_t *fp;

	fp = fd_getfile(fd);
	if (fp == NULL)
		return SET_ERROR(EBADF);
	if (fp->f_type != DTYPE_INOTIFY) {
		fd_putfile(fd);
		return SET_ERROR(EINVAL);
	}
	*fpp = fp;
	return 0;
}

/*
 * Take a number for a new watch.  Numbers are used again as late as
 * possible: events of an old watch may still be in the queue.
 */
static int
inotify_newwd(struct inotify_softc *sc)
{
	int wd;

	KASSERT(mutex_owned(&sc->is_lock));

	do {
		wd = sc->is_nextwd;
		sc->is_nextwd = wd == INT_MAX ? 1 : wd + 1;
	} while (rb_tree_find_node(&sc->is_watches, &wd) != NULL);
	return wd;
}

/*
 * Watch a vnode, which is locked and referenced.
 */
static int
inotify_add_vnode(struct inotify_softc *sc, struct vnode *vp, uint32_t mask,
    int *wdp)
{
	struct inotify_watch *w, *new;
	struct vnode_klist *vk;
	uint32_t flags;
	long interest;
	int error;

	KASSERT(VOP_ISLOCKED(vp) != LK_NONE);

	flags = mask & (IN_MASK_ADD | IN_MASK_CREATE);
	mask &= ~flags;

	new = kmem_zalloc(sizeof(*new), KM_SLEEP);

	/*
	 * The vnode lock keeps vn_inotify_revoke() away, so that no watch
	 * is added behind its back.
	 */
	mutex_enter(vp->v_interlock);
	vk = vp->v_klist;
	mutex_enter(&sc->is_lock);

	LIST_FOREACH(w, &vk->vk_watches, w_vlink) {
		if (w->w_sc == sc && w->w_active)
			break;
	}
	if (w != NULL) {
		error = 0;
		if ((flags & IN_MASK_CREATE) != 0)
			error = SET_ERROR(EEXIST);
		else if ((flags & IN_MASK_ADD) != 0)
			w->w_mask |= mask;
		else
			w->w_mask = mask;
		*wdp = w->w_wd;
		goto out;
	}

	if (atomic_inc_uint_nv(&inotify_nwatches) >
	    (u_int)MAX(inotify_watches_limit(), 0)) {
		atomic_dec_uint(&inotify_nwatches);
		error = SET_ERROR(ENOSPC);
		goto out;
	}
	if (chginotifywatchcnt(sc->is_uid, 1) > inotify_user_watches_limit()) {
		(void)chginotifywatchcnt(sc->is_uid, -1);
		atomic_dec_uint(&inotify_nwatches);
		error = SET_ERROR(ENOSPC);
		goto out;
	}

	w = new;
	new = NULL;
	vref(vp);
	w->w_vp = vp;
	atomic_inc_uint(&sc->is_refcnt);
	w->w_sc = sc;
	w->w_mask = mask;
	w->w_wd = *wdp = inotify_newwd(sc);
	(void)rb_tree_insert_node(&sc->is_watches, w);
	w->w_active = true;
	LIST_INSERT_HEAD(&vk->vk_watches, w, w_vlink);
	w->w_linked = true;
	interest = vk->vk_interest | VK_INOTIFY;
	if (vp->v_type == VDIR)
		interest |= VK_INOTIFY_NAMES;
	atomic_store_relaxed(&vk->vk_interest, interest);
	mutex_exit(&sc->is_lock);
	mutex_exit(vp->v_interlock);

	/*
	 * Files whose names are in the cache already get their mark now,
	 * others when their names are entered.
	 */
	if (vp->v_type == VDIR)
		cache_inotify_children(VN_KLIST_VNODE(vp));
	return 0;

out:
	mutex_exit(&sc->is_lock);
	mutex_exit(vp->v_interlock);
	kmem_free(new, sizeof(*new));
	return error;
}

int
do_inotify_add_watch(struct lwp *l, int fd, const char *upath, uint32_t mask,
    uint32_t nflags, register_t *retval)
{
	struct pathbuf *pb;
	struct nameidata nd;
	struct vnode *vp;
	file_t *fp;
	int error, wd;

	if ((mask & IN_ALL_EVENTS) == 0 ||
	    (mask & ~(IN_ALL_EVENTS | _IN_ALL_FLAGS | _IN_ALL_RETFLAGS)) != 0)
		return SET_ERROR(EINVAL);
	if ((mask & (IN_MASK_ADD | IN_MASK_CREATE)) ==
	    (IN_MASK_ADD | IN_MASK_CREATE))
		return SET_ERROR(EINVAL);

	error = inotify_getfile(fd, &fp);
	if (error != 0)
		return error;

	error = pathbuf_copyin(upath, &pb);
	if (error != 0)
		goto out;
	NDINIT(&nd, LOOKUP,
	    ((mask & IN_DONT_FOLLOW) != 0 ? NOFOLLOW : FOLLOW) | nflags, pb);
	error = namei(&nd);
	pathbuf_destroy(pb);
	if (error != 0)
		goto out;
	vp = nd.ni_vp;

	/* This fails if the vnode has lost its file system. */
	error = vn_lock(vp, LK_SHARED);
	if (error != 0) {
		vrele(vp);
		goto out;
	}
	if ((mask & IN_ONLYDIR) != 0 && vp->v_type != VDIR)
		error = SET_ERROR(ENOTDIR);
	if (error == 0)
		error = VOP_ACCESS(vp, VREAD, l->l_cred);
	if (error == 0) {
		error = inotify_add_vnode(fp->f_inotify, vp,
		    mask & (IN_ALL_EVENTS | _IN_ALL_FLAGS), &wd);
	}
	VOP_UNLOCK(vp);
	vrele(vp);
	if (error == 0)
		*retval = wd;
out:
	fd_putfile(fd);
	return error;
}

int
do_inotify_rm_watch(struct lwp *l, int fd, int wd, register_t *retval)
{
	struct inotify_softc *sc;
	struct inotify_record *rec;
	struct inotify_watch *w;
	file_t *fp;
	int error;

	error = inotify_getfile(fd, &fp);
	if (error != 0)
		return error;
	sc = fp->f_inotify;

	rec = inotify_record_alloc(wd, IN_IGNORED, 0, NULL, 0, KM_SLEEP);
	mutex_enter(&sc->is_lock);
	w = rb_tree_find_node(&sc->is_watches, &wd);
	if (w != NULL) {
		inotify_watch_deactivate(w);
		inotify_queue(sc, rec);
	}
	mutex_exit(&sc->is_lock);
	if (w != NULL) {
		inotify_watch_destroy(w);
		*retval = 0;
	} else {
		inotify_record_free(rec);
		error = SET_ERROR(EINVAL);
	}
	fd_putfile(fd);
	return error;
}

int
sys_inotify_init1(struct lwp *l, const struct sys_inotify_init1_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) flags;
	} */

	return do_inotify_init(l, SCARG(uap, flags), retval);
}

int
sys_inotify_add_watch(struct lwp *l,
    const struct sys_inotify_add_watch_args *uap, register_t *retval)
{
	/* {
		syscallarg(int) fd;
		syscallarg(const char *) path;
		syscallarg(uint32_t) mask;
	} */

	return do_inotify_add_watch(l, SCARG(uap, fd), SCARG(uap, path),
	    SCARG(uap, mask), 0, retval);
}

int
sys_inotify_rm_watch(struct lwp *l,
    const struct sys_inotify_rm_watch_args *uap, register_t *retval)
{
	/* {
		syscallarg(int) fd;
		syscallarg(int) wd;
	} */

	return do_inotify_rm_watch(l, SCARG(uap, fd), SCARG(uap, wd), retval);
}

/*
 * sysctl vfs.inotify
 */

/*
 * A limit on watches: show the default while none is set.
 */
static int
inotify_sysctl_limit(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	int *limitp = rnode->sysctl_data;
	int error, val;

	val = limitp == &inotify_max_watches ? inotify_watches_limit() :
	    inotify_user_watches_limit();
	node.sysctl_data = &val;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error != 0 || newp == NULL)
		return error;
	if (val < 0)
		return SET_ERROR(EINVAL);
	atomic_store_relaxed(limitp, val);
	return 0;
}

SYSCTL_SETUP(sysctl_vfs_inotify_setup, "sysctl vfs.inotify subtree setup")
{
	const struct sysctlnode *rnode;

	sysctl_createv(clog, 0, NULL, &rnode,
	    CTLFLAG_PERMANENT, CTLTYPE_NODE, "inotify",
	    SYSCTL_DESCR("inotify(2) limits and state"),
	    NULL, 0, NULL, 0,
	    CTL_VFS, CTL_CREATE, CTL_EOL);
	if (rnode == NULL)
		return;

	sysctl_createv(clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE, CTLTYPE_INT,
	    "max_queued_events",
	    SYSCTL_DESCR("Events that wait to be read, per descriptor"),
	    NULL, 0, &inotify_max_queued_events, 0,
	    CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE, CTLTYPE_INT,
	    "max_user_instances",
	    SYSCTL_DESCR("Descriptors per user"),
	    NULL, 0, &inotify_max_user_instances, 0,
	    CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE, CTLTYPE_INT,
	    "max_user_watches",
	    SYSCTL_DESCR("Watches per user (0: a third of kern.maxvnodes)"),
	    inotify_sysctl_limit, 0, &inotify_max_user_watches, 0,
	    CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE, CTLTYPE_INT,
	    "max_watches",
	    SYSCTL_DESCR("Watches of all users (0: half of kern.maxvnodes)"),
	    inotify_sysctl_limit, 0, &inotify_max_watches, 0,
	    CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE, CTLTYPE_INT,
	    "coalesce",
	    SYSCTL_DESCR("Drop an event equal to the one before it"),
	    NULL, 0, &inotify_coalesce, 0,
	    CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT, CTLTYPE_INT,
	    "watches",
	    SYSCTL_DESCR("Watches in use"),
	    NULL, 0, &inotify_nwatches, 0,
	    CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT, CTLTYPE_LONG,
	    "event_drops",
	    SYSCTL_DESCR("Events lost for want of memory or queue space"),
	    NULL, 0, &inotify_event_drops, 0,
	    CTL_CREATE, CTL_EOL);
}
