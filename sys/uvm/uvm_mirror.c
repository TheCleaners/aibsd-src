/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * uvm_mirror.c: memory of a process that a device uses too
 *
 * A mirror is a range of an address space that a driver has given to a
 * device.  Its pages are pinned (uvm_pin(9)) as long as the device may use
 * them, so none of them is freed, paged out, moved or copied under the
 * device.  Unlike with a pin alone, the driver learns when the process
 * changes the range, stops the device, and the pins go.  So the device never
 * uses a page that the process does not have there.
 *
 * Whoever changes a range does this:
 *
 *	uvm_mirror_begin()	marks the mirrors that the range hits invalid,
 *				one after the other: has the driver stop the
 *				device, which may take long, and unpins
 *	the change
 *	uvm_mirror_end()	lets the drivers go on
 *
 * A driver that wants its device to use the range does this:
 *
 *  again:
 *	seq = uvm_mirror_read_begin()		waits for changes to end
 *	uvm_mirror_getpages(seq)		EBUSY if there was another
 *	lock what the callback locks as well
 *	if the callback has been called since:
 *		unlock and goto again
 *	give the pages to the device
 *	unlock
 *
 * To pin a page makes it the process's own, and fork begins with a call back;
 * so a write by the process never replaces a page that a device has, and a
 * page fault has nobody to call.
 *
 * The page daemon does not wait for a device: it does not see the pages, as
 * for any pin.  If memory is short it wakes a thread that calls mirrors back,
 * those first that got their pages longest ago: as many as are missing, and
 * for what is written to swap space as much as is their part of the memory
 * that could have been.
 *
 * An object whose pages go while they are mapped, because a file is cut
 * short, has no map to begin with.  uvm_mirror_object_begin() looks through
 * all mirrors for its pages.  Until uvm_mirror_object_end() no mirror gets
 * a page of the object, and what somebody had pinned but not yet entered
 * when it looked is dropped again (mirror_cuts).
 *
 * The pages belong to the mirror and not to the subscription.  A driver may
 * unsubscribe while the device still uses them, if it holds the mirror
 * (uvm_mirror_hold) until that is over.  From then on it is as with
 * uvm_pin(9): the process may change the range and the device has the old
 * pages.
 *
 * tests/models/uvm/UvmMirror.tla is a model of this.
 *
 * Lock order: map, ms_lock, mirror_lock; ms_lock, page interlock.  Neither
 * ms_lock nor mirror_lock is held in a callback, or taken with the lock of
 * an amap or object held.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include "opt_uvm.h"

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/condvar.h>
#include <sys/kauth.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/kthread.h>
#include <sys/mutex.h>
#include <sys/once.h>
#include <sys/proc.h>
#include <sys/rbtree.h>
#include <sys/sdt.h>
#include <sys/sysctl.h>
#include <sys/uidinfo.h>

#include <uvm/uvm.h>
#include <uvm/uvm_mirror.h>
#include <uvm/uvm_pdpolicy.h>
#include <uvm/uvm_pin.h>

/* Pages to pin before looking whether that is still wanted. */
#define	MIRROR_BATCH		512

/* The mirrors of an address space. */
struct uvm_mirror_space {
	kmutex_t	ms_lock;
	kcondvar_t	ms_cv;		/* ms_seq, um_calls */
	rb_tree_t	ms_tree;	/* by um_start */
	vsize_t		ms_maxlen;	/* no mirror is longer */
	u_long		ms_seq;		/* odd: something is invalid */
	u_int		ms_active;	/* changes that have begun */
	bool		ms_dead;	/* the address space has ended */
	u_int		ms_refs;	/* mirror_lock */
	LIST_ENTRY(uvm_mirror_space) ms_list; /* mirror_lock */
};

struct uvm_mirror {
	struct uvm_mirror_space *um_space;
	struct vmspace	*um_vm;		/* held while subscribed */
	const struct uvm_mirror_ops *um_ops;
	void		*um_arg;
	vaddr_t		um_start;
	vaddr_t		um_end;
	struct uidinfo	*um_uip;	/* whose pages are counted */
	u_int		um_refs;	/* atomic */

	/* ms_lock */
	rb_node_t	um_node;
	u_long		um_seq;		/* odd; ms_seq: invalid now */
	u_int		um_calls;	/* calls that have not returned */
	bool		um_removed;
	bool		um_objects;	/* may have pages of objects */
	u_long		um_npinned;
	uintptr_t	*um_slots;	/* a pinned page each, or 0 */

	/* mirror_lock */
	TAILQ_ENTRY(uvm_mirror) um_lru;
	bool		um_onlru;
	u_int		um_backoff;	/* ticks */
	int		um_reclaimed;	/* getticks() */
	bool		um_wait;	/* reclaimed, and not back yet */
	int		um_spared;	/* getticks(): not before this */
};

static kmutex_t mirror_lock __cacheline_aligned;
static LIST_HEAD(, uvm_mirror_space) mirror_spaces =
    LIST_HEAD_INITIALIZER(mirror_spaces);
/* Those that have pages; the one that had its latest longest ago first. */
static TAILQ_HEAD(, uvm_mirror) mirror_lru =
    TAILQ_HEAD_INITIALIZER(mirror_lru);
static u_long mirror_cuts;		/* objects that began to give up pages */
static u_long mirror_cuts_done;
static kcondvar_t mirror_cuts_cv;

static kmutex_t mirror_reclaim_lock __cacheline_aligned;
static kcondvar_t mirror_reclaim_cv;
static bool mirror_reclaim_run;
static int mirror_swapped;		/* uvmexp.pgswapout, last time */

/* vm.pin.mirrored, vm.pin.mirrored_max; 0: MIRROR_MAX_DEFAULT */
u_long uvm_mirrored __cacheline_aligned;
static u_long mirror_max;
#define	MIRROR_MAX_DEFAULT	((u_long)uvmexp.npages / 4 * 3)
static u_long mirror_reclaims;		/* vm.pin.reclaims */

/* A mirror called back for memory leaves it to others for so long. */
#define	MIRROR_WAIT_MAX		hz
/* And is spared for between these once it is back. */
#define	MIRROR_BACKOFF_MIN	MAX(1, hz / 4)
#define	MIRROR_BACKOFF_MAX	(8 * hz)

static void	mirror_reclaim_thread(void *);

static signed int
mirror_compare_nodes(void *ctx, const void *n1, const void *n2)
{
	const struct uvm_mirror * const a = n1, * const b = n2;

	if (a->um_start != b->um_start)
		return a->um_start < b->um_start ? -1 : 1;
	if (a != b)
		return (uintptr_t)a < (uintptr_t)b ? -1 : 1;
	return 0;
}

/* Many may begin at the same address: a key comes before all of those. */
static signed int
mirror_compare_key(void *ctx, const void *n, const void *key)
{
	const struct uvm_mirror * const um = n;

	return um->um_start < *(const vaddr_t *)key ? -1 : 1;
}

static const rb_tree_ops_t mirror_tree_ops = {
	.rbto_compare_nodes = mirror_compare_nodes,
	.rbto_compare_key = mirror_compare_key,
	.rbto_node_offset = offsetof(struct uvm_mirror, um_node),
	.rbto_context = NULL,
};

static int
mirror_init(void)
{

	mutex_init(&mirror_lock, MUTEX_DEFAULT, IPL_NONE);
	cv_init(&mirror_cuts_cv, "mirrcut");
	mutex_init(&mirror_reclaim_lock, MUTEX_DEFAULT, IPL_NONE);
	cv_init(&mirror_reclaim_cv, "mirrrecl");
	/* Now, as it is needed when there is no memory for it. */
	return kthread_create(PRI_VM, KTHREAD_MPSAFE, NULL,
	    mirror_reclaim_thread, NULL, NULL, "mirrorreclaim");
}

static inline u_long
mirror_slot(const struct uvm_mirror *um, vaddr_t va)
{

	KASSERT(va >= um->um_start);
	KASSERT(va <= um->um_end);
	return atop(va - um->um_start);
}

static inline u_long
mirror_npages(const struct uvm_mirror *um)
{

	return atop(um->um_end - um->um_start);
}

static int
mirror_charge(struct uvm_mirror *um, u_long npages)
{
	u_long max = atomic_load_relaxed(&mirror_max);

	if (max == 0)
		max = MIRROR_MAX_DEFAULT;
	if (atomic_add_long_nv(&uvm_mirrored, npages) > max) {
		atomic_add_long(&uvm_mirrored, -(long)npages);
		return SET_ERROR(ENOMEM);
	}
	atomic_add_long(&um->um_uip->ui_mirrorcnt, npages);
	return 0;
}

static void
mirror_uncharge(struct uvm_mirror *um, u_long npages)
{

	KASSERT(npages <= atomic_load_relaxed(&uvm_mirrored));
	KASSERT(npages <= atomic_load_relaxed(&um->um_uip->ui_mirrorcnt));
	atomic_add_long(&um->um_uip->ui_mirrorcnt, -(long)npages);
	atomic_add_long(&uvm_mirrored, -(long)npages);
}

/*
 * mirror_letgo: unpin the pages of slots [first, last)
 *
 * => soon: the page daemon is to take them soon.
 */
static u_long
mirror_letgo(struct uvm_mirror *um, u_long first, u_long last, bool soon)
{
	u_long i, n = 0;

	KASSERT(last <= mirror_npages(um));
	if (um->um_npinned == 0)
		return 0;
	KASSERT(um->um_slots != NULL);
	for (i = first; i < last; i++) {
		if (um->um_slots[i] == 0)
			continue;
		uvm_page_unpin_to(UVM_MIRROR_PAGE(um->um_slots[i]),
		    soon ? PQ_INTENT_I : PQ_INTENT_A);
		um->um_slots[i] = 0;
		n++;
	}
	KASSERT(n <= um->um_npinned);
	um->um_npinned -= n;
	if (um->um_npinned == 0)
		um->um_objects = false;
	mirror_uncharge(um, n);
	return n;
}

/*
 * Address spaces with mirrors
 */

static void
mirror_space_rele(struct uvm_mirror_space *ms)
{

	mutex_enter(&mirror_lock);
	KASSERT(ms->ms_refs > 0);
	if (--ms->ms_refs > 0) {
		mutex_exit(&mirror_lock);
		return;
	}
	LIST_REMOVE(ms, ms_list);
	mutex_exit(&mirror_lock);

	KASSERT(ms->ms_active == 0);
	KASSERT(RB_TREE_MIN(&ms->ms_tree) == NULL);
	cv_destroy(&ms->ms_cv);
	mutex_destroy(&ms->ms_lock);
	kmem_free(ms, sizeof(*ms));
}

static struct uvm_mirror_space *
mirror_space_get(struct vm_map *map)
{
	struct uvm_mirror_space *ms;

	/*
	 * Changes look at map->mirrors with the map locked, and again at
	 * their end.
	 */
	vm_map_lock(map);
	ms = map->mirrors;
	if (ms == NULL) {
		ms = kmem_zalloc(sizeof(*ms), KM_SLEEP);
		mutex_init(&ms->ms_lock, MUTEX_DEFAULT, IPL_NONE);
		cv_init(&ms->ms_cv, "mirror");
		rb_tree_init(&ms->ms_tree, &mirror_tree_ops);
		ms->ms_seq = 2;
		ms->ms_refs = 1;
		mutex_enter(&mirror_lock);
		LIST_INSERT_HEAD(&mirror_spaces, ms, ms_list);
		mutex_exit(&mirror_lock);
		map->mirrors = ms;
	}
	vm_map_unlock(map);
	return ms;
}

/*
 * uvm_mirror_space_free: the vmspace goes, and with it the last mirror went
 */
void
uvm_mirror_space_free(struct uvm_mirror_space *ms)
{

	mirror_space_rele(ms);
}

static void
mirror_enter(struct uvm_mirror_space *ms)
{

	KASSERT(mutex_owned(&ms->ms_lock));
	ms->ms_active++;
	KASSERT(ms->ms_active != 0);
}

static void
mirror_exit(struct uvm_mirror_space *ms)
{

	KASSERT(mutex_owned(&ms->ms_lock));
	KASSERT(ms->ms_active > 0);
	if (--ms->ms_active == 0 && (ms->ms_seq & 1) != 0) {
		ms->ms_seq++;
		cv_broadcast(&ms->ms_cv);
	}
}

/*
 * mirror_call: stop the device for [start, end) of a mirror, and unpin
 *
 * => between mirror_enter() and mirror_exit(), with ms_lock held, which is
 *    released and taken again.  The mirror stays in the tree meanwhile.
 */
static u_long
mirror_call(struct uvm_mirror *um, vaddr_t start, vaddr_t end,
    enum uvm_mirror_why why)
{
	struct uvm_mirror_space * const ms = um->um_space;
	u_long n;

	KASSERT(mutex_owned(&ms->ms_lock));
	KASSERT(ms->ms_active > 0);
	KASSERT(!um->um_removed);

	start = MAX(start, um->um_start);
	end = MIN(end, um->um_end);
	KASSERT(start < end);

	/* From here on nobody enters a page. */
	ms->ms_seq |= 1;
	um->um_seq = ms->ms_seq;
	um->um_calls++;
	mutex_exit(&ms->ms_lock);

	(*um->um_ops->umo_invalidate)(um->um_arg, start, end, why,
	    um->um_seq);

	mutex_enter(&ms->ms_lock);
	KASSERT(um->um_seq == ms->ms_seq);
	n = mirror_letgo(um, mirror_slot(um, start), mirror_slot(um, end),
	    why == UVM_MIRROR_RECLAIM);
	KASSERT(um->um_calls > 0);
	return n;
}

/* Afterwards, once the caller does not need its place in the tree. */
static void
mirror_called(struct uvm_mirror *um)
{

	KASSERT(mutex_owned(&um->um_space->ms_lock));
	if (--um->um_calls == 0 && um->um_removed)
		cv_broadcast(&um->um_space->ms_cv);
}

void
uvm_mirror_space_begin(struct uvm_mirror_space *ms, vaddr_t start,
    vaddr_t end, enum uvm_mirror_why why)
{
	struct uvm_mirror *um, *next;
	vaddr_t from;

	ASSERT_SLEEPABLE();

	mutex_enter(&ms->ms_lock);
	mirror_enter(ms);
	/* Those of a dead address space have been called, and get no pages. */
	if (start >= end || ms->ms_dead)
		goto out;
	from = start > ms->ms_maxlen ? start - ms->ms_maxlen : 0;
	for (um = rb_tree_find_node_geq(&ms->ms_tree, &from);
	    um != NULL && um->um_start < end; um = next) {
		if (um->um_end <= start || um->um_removed) {
			next = RB_TREE_NEXT(&ms->ms_tree, um);
			continue;
		}
		(void)mirror_call(um, start, end, why);
		next = RB_TREE_NEXT(&ms->ms_tree, um);
		mirror_called(um);
	}
out:	mutex_exit(&ms->ms_lock);
}

void
uvm_mirror_space_end(struct uvm_mirror_space *ms)
{

	mutex_enter(&ms->ms_lock);
	mirror_exit(ms);
	mutex_exit(&ms->ms_lock);
}

/*
 * uvm_mirror_space_exit: the last process with the address space is gone
 */
void
uvm_mirror_space_exit(struct uvm_mirror_space *ms)
{

	uvm_mirror_space_begin(ms, 0, ~(vaddr_t)0, UVM_MIRROR_EXIT);
	mutex_enter(&ms->ms_lock);
	ms->ms_dead = true;
	mirror_exit(ms);
	mutex_exit(&ms->ms_lock);
}

/*
 * Objects that give up pages
 */

/*
 * uvm_mirror_object_use: a page of the object is going to be pinned for a
 * mirror
 *
 * => object write locked.
 * => false: not now, the object is giving up pages.  mirror_cuts_done
 *    changes after that.
 */
bool
uvm_mirror_object_use(struct uvm_object *uobj)
{

	KASSERT(rw_write_held(uobj->vmobjlock));
	if ((atomic_load_relaxed(&uobj->uo_mirror) & UVM_MIRROR_USED) == 0) {
		atomic_or_uint(&uobj->uo_mirror, UVM_MIRROR_USED);
		membar_sync();
	}
	return atomic_load_relaxed(&uobj->uo_mirror) < UVM_MIRROR_CUT;
}

/* Call back what has pages of [start, end) of the object. */
static void
mirror_space_cut(struct uvm_mirror_space *ms, struct uvm_object *uobj,
    voff_t start, voff_t end)
{
	struct uvm_mirror *um, *next;
	struct vm_page *pg;
	u_long i, first, last;

	mutex_enter(&ms->ms_lock);
	mirror_enter(ms);
	for (um = RB_TREE_MIN(&ms->ms_tree); um != NULL; um = next) {
		first = ULONG_MAX;
		last = 0;
		if (um->um_objects && !um->um_removed) {
			for (i = 0; i < mirror_npages(um); i++) {
				if (um->um_slots[i] == 0)
					continue;
				/* Its pin keeps it a page, if no more. */
				pg = UVM_MIRROR_PAGE(um->um_slots[i]);
				if (atomic_load_relaxed(&pg->uobject) != uobj ||
				    pg->offset < start || pg->offset >= end)
					continue;
				first = MIN(first, i);
				last = i + 1;
			}
		}
		if (last == 0) {
			next = RB_TREE_NEXT(&ms->ms_tree, um);
			continue;
		}
		(void)mirror_call(um, um->um_start + ptoa(first),
		    um->um_start + ptoa(last), UVM_MIRROR_CLEAR);
		next = RB_TREE_NEXT(&ms->ms_tree, um);
		mirror_called(um);
	}
	mirror_exit(ms);
	mutex_exit(&ms->ms_lock);
}

/*
 * uvm_mirror_object_begin: the pages of [start, end) of the object are going
 * to be freed, whoever has them; end 0 is the end of the object
 *
 * => object write locked; the lock may be released and taken again.
 * => no mirror gets a page of the object until uvm_mirror_object_end().
 */
void
uvm_mirror_object_begin(struct uvm_object *uobj, voff_t start, voff_t end)
{
	struct uvm_mirror_space *ms, *next;

	KASSERT(rw_write_held(uobj->vmobjlock));

	if (__predict_true((atomic_add_int_nv(&uobj->uo_mirror,
	    UVM_MIRROR_CUT) & UVM_MIRROR_USED) == 0))
		return;

	if (end == 0)
		end = __type_max(voff_t);
	rw_exit(uobj->vmobjlock);

	mutex_enter(&mirror_lock);
	/*
	 * Who has pinned pages and not entered them yet sees this when it
	 * does, or has entered them before we look.
	 */
	mirror_cuts++;
	ms = LIST_FIRST(&mirror_spaces);
	if (ms != NULL)
		ms->ms_refs++;
	while (ms != NULL) {
		mutex_exit(&mirror_lock);
		mirror_space_cut(ms, uobj, start, end);
		mutex_enter(&mirror_lock);
		next = LIST_NEXT(ms, ms_list);
		if (next != NULL)
			next->ms_refs++;
		mutex_exit(&mirror_lock);
		mirror_space_rele(ms);
		mutex_enter(&mirror_lock);
		ms = next;
	}
	mutex_exit(&mirror_lock);

	rw_enter(uobj->vmobjlock, RW_WRITER);
}

/*
 * uvm_mirror_object_end: they are, and the object has its new size
 *
 * => the object may be locked or not.
 */
void
uvm_mirror_object_end(struct uvm_object *uobj)
{
	u_int v;

	KASSERT(atomic_load_relaxed(&uobj->uo_mirror) >= UVM_MIRROR_CUT);
	membar_release();
	v = atomic_add_int_nv(&uobj->uo_mirror, -(int)UVM_MIRROR_CUT);
	if (__predict_true((v & UVM_MIRROR_USED) == 0))
		return;
	mutex_enter(&mirror_lock);
	mirror_cuts_done++;
	cv_broadcast(&mirror_cuts_cv);
	mutex_exit(&mirror_lock);
}

/*
 * Mirrors, for drivers
 */

/*
 * uvm_mirror_create: subscribe to [start, start + len) of an address space
 *
 * => the caller has a reference to the vmspace.
 * => nothing need be mapped there.
 * => *seqp is a sequence number that is out of date, to begin with.  It and
 *    *ump are set before the first call.
 */
int
uvm_mirror_create(struct vmspace *vm, vaddr_t start, vsize_t len,
    const struct uvm_mirror_ops *ops, void *arg, struct uvm_mirror **ump,
    u_long *seqp)
{
	static ONCE_DECL(once);
	struct uvm_mirror_space *ms;
	struct uvm_mirror *um;
	int error;

	if ((start & PAGE_MASK) != 0 || (len & PAGE_MASK) != 0 || len == 0 ||
	    start + len < start || VM_MAP_IS_KERNEL(&vm->vm_map))
		return SET_ERROR(EINVAL);
	KASSERT(vm->vm_refcnt > 0);

	error = RUN_ONCE(&once, mirror_init);
	if (error != 0)
		return error;

	um = kmem_zalloc(sizeof(*um), KM_SLEEP);
	um->um_vm = vm;
	um->um_ops = ops;
	um->um_arg = arg;
	um->um_start = start;
	um->um_end = start + len;
	um->um_uip = uid_find(kauth_cred_geteuid(curlwp->l_cred));
	um->um_refs = 1;
	uvmspace_hold(vm);

	ms = mirror_space_get(&vm->vm_map);
	um->um_space = ms;
	mutex_enter(&mirror_lock);
	ms->ms_refs++;
	mutex_exit(&mirror_lock);

	mutex_enter(&ms->ms_lock);
	KASSERT(!ms->ms_dead);
	if (ms->ms_active > 0) {
		/* Maybe here.  Wait for it before the first pages. */
		ms->ms_seq |= 1;
		um->um_seq = ms->ms_seq;
	} else {
		um->um_seq = ms->ms_seq - 1;
	}
	KASSERT((um->um_seq & 1) != 0);
	*seqp = um->um_seq;
	*ump = um;
	if (RB_TREE_MIN(&ms->ms_tree) == NULL)
		ms->ms_maxlen = 0;
	ms->ms_maxlen = MAX(ms->ms_maxlen, len);
	rb_tree_insert_node(&ms->ms_tree, um);
	mutex_exit(&ms->ms_lock);
	return 0;
}

/*
 * uvm_mirror_remove: no calls any more
 *
 * => waits for those that are being made: not from a call.
 * => gives the mirror back.  The pages stay as long as somebody holds it.
 */
void
uvm_mirror_remove(struct uvm_mirror *um)
{
	struct uvm_mirror_space * const ms = um->um_space;

	mutex_enter(&ms->ms_lock);
	KASSERT(!um->um_removed);
	um->um_removed = true;
	while (um->um_calls > 0)
		cv_wait(&ms->ms_cv, &ms->ms_lock);
	rb_tree_remove_node(&ms->ms_tree, um);
	mutex_exit(&ms->ms_lock);

	mutex_enter(&mirror_lock);
	if (um->um_onlru) {
		TAILQ_REMOVE(&mirror_lru, um, um_lru);
		um->um_onlru = false;
	}
	mutex_exit(&mirror_lock);

	uvmspace_drop(um->um_vm);
	um->um_vm = NULL;
	uvm_mirror_rele(um);
}

void
uvm_mirror_hold(struct uvm_mirror *um)
{

	KASSERT(atomic_load_relaxed(&um->um_refs) > 0);
	atomic_inc_uint(&um->um_refs);
}

/*
 * uvm_mirror_rele: undo uvm_mirror_hold(); the last one unpins the pages
 */
void
uvm_mirror_rele(struct uvm_mirror *um)
{

	KASSERT(atomic_load_relaxed(&um->um_refs) > 0);
	membar_release();
	if (atomic_dec_uint_nv(&um->um_refs) > 0)
		return;
	membar_acquire();

	KASSERT(um->um_removed);
	KASSERT(um->um_calls == 0);
	KASSERT(!um->um_onlru);
	(void)mirror_letgo(um, 0, mirror_npages(um), false);
	KASSERT(um->um_npinned == 0);
	if (um->um_slots != NULL)
		kmem_free(um->um_slots,
		    mirror_npages(um) * sizeof(um->um_slots[0]));
	mirror_space_rele(um->um_space);
	kmem_free(um, sizeof(*um));
}

/*
 * uvm_mirror_read_begin: wait until no change of the range is going on, and
 * return the sequence number, which changes with the next one
 */
u_long
uvm_mirror_read_begin(struct uvm_mirror *um)
{
	struct uvm_mirror_space * const ms = um->um_space;
	u_long seq;

	mutex_enter(&ms->ms_lock);
	while (um->um_seq == ms->ms_seq)
		cv_wait(&ms->ms_cv, &ms->ms_lock);
	seq = um->um_seq;
	mutex_exit(&ms->ms_lock);
	return seq;
}

/* Is the slot good for this use? */
static inline bool
mirror_slot_ok(uintptr_t slot, int flags)
{

	return slot != 0 &&
	    ((flags & UVM_PIN_WRITE) == 0 || (slot & UVM_MIRROR_WRITE) != 0);
}

static bool
mirror_short(void)
{

	return uvm_availmem(false) + uvmexp.paging < uvmexp.freetarg;
}

/*
 * The mirror was called back for memory just now.  If it had it back at once
 * nobody else would get any.
 */
static void
mirror_wait(struct uvm_mirror *um)
{
	bool wait;
	int since;

	mutex_enter(&mirror_lock);
	wait = um->um_wait;
	since = um->um_reclaimed;
	mutex_exit(&mirror_lock);
	while (wait && mirror_short() && getticks() - since < MIRROR_WAIT_MAX)
		kpause("mirrmem", false, MAX(1, hz / 50), NULL);
}

/* The mirror has pages, the latest now. */
static void
mirror_used(struct uvm_mirror *um)
{
	const int now = getticks();

	mutex_enter(&mirror_lock);
	if (um->um_wait) {
		um->um_wait = false;
		um->um_spared = now + um->um_backoff;
	}
	/* um_removed is set before this lock is taken to remove it. */
	if (um->um_onlru)
		TAILQ_REMOVE(&mirror_lru, um, um_lru);
	um->um_onlru = true;
	TAILQ_INSERT_TAIL(&mirror_lru, um, um_lru);
	mutex_exit(&mirror_lock);
}

/*
 * mirror_enter_pages: put n pages that have been pinned into the slots
 *
 * => returns how many of them are left over, in pgs[] from the start.
 */
static u_long
mirror_enter_pages(struct uvm_mirror *um, u_long first, u_long n, int flags,
    struct vm_page **pgs)
{
	const uintptr_t w = (flags & UVM_PIN_WRITE) != 0 ? UVM_MIRROR_WRITE : 0;
	uintptr_t *slot;
	u_long i, left = 0;

	KASSERT(mutex_owned(&um->um_space->ms_lock));
	for (i = 0; i < n; i++) {
		slot = &um->um_slots[first + i];
		if (*slot != 0) {
			/*
			 * Somebody else was faster, or it was for reading.
			 * No change was in between: it is the same page.
			 */
			KASSERT(UVM_MIRROR_PAGE(*slot) == pgs[i]);
			*slot |= w;
			pgs[left++] = pgs[i];
			continue;
		}
		if (atomic_load_relaxed(&pgs[i]->uobject) != NULL)
			um->um_objects = true;
		*slot = (uintptr_t)pgs[i] | w;
		um->um_npinned++;
	}
	return left;
}

/*
 * uvm_mirror_getpages: pin npages pages of the mirror, from va on
 *
 * => the caller has a reference to the vmspace, and nothing of it locked.
 * => seq is from uvm_mirror_read_begin().  EBUSY if that is out of date.
 * => flags are UVM_PIN_READ and UVM_PIN_WRITE.
 * => slots[] is for UVM_MIRROR_PAGE() and UVM_MIRROR_WRITE.  What is there
 *    is good until the next call.  If there is an error it is nothing.
 */
int
uvm_mirror_getpages(struct uvm_mirror *um, vaddr_t va, u_long npages,
    int flags, u_long seq, uintptr_t *slots)
{
	struct uvm_mirror_space * const ms = um->um_space;
	const u_long first = mirror_slot(um, va);
	const u_long total = mirror_npages(um);
	const size_t pgsize = MIN(npages, MIRROR_BATCH) *
	    sizeof(struct vm_page *);
	struct vm_page **pgs;
	uintptr_t *new = NULL;
	u_long i, n, done, left, cuts, cuts_done;
	int error = 0;

	ASSERT_SLEEPABLE();
	KASSERT((va & PAGE_MASK) == 0);
	KASSERT(npages > 0);
	KASSERT(npages <= total - first);

	mirror_wait(um);

	pgs = kmem_alloc(pgsize, KM_SLEEP);
	if (atomic_load_relaxed(&um->um_slots) == NULL)
		new = kmem_zalloc(total * sizeof(*new), KM_SLEEP);

	mutex_enter(&ms->ms_lock);
	if (um->um_slots == NULL) {
		um->um_slots = new;
		new = NULL;
	}
	for (i = 0; i < npages; ) {
		KASSERT(!um->um_removed);
		if (ms->ms_dead) {
			error = SET_ERROR(EFAULT);
			break;
		}
		if (um->um_seq != seq) {
			error = SET_ERROR(EBUSY);
			break;
		}
		KASSERT(seq != ms->ms_seq);

		/* What is there already. */
		for (n = 0; i < npages && n < MIRROR_BATCH &&
		    mirror_slot_ok(um->um_slots[first + i], flags); i++, n++)
			slots[i] = um->um_slots[first + i];
		if (n > 0) {
			mutex_exit(&ms->ms_lock);
			preempt_point();
			mutex_enter(&ms->ms_lock);
			continue;
		}
		for (n = 1; i + n < npages && n < MIRROR_BATCH &&
		    !mirror_slot_ok(um->um_slots[first + i + n], flags); n++)
			continue;
		mutex_exit(&ms->ms_lock);

		error = mirror_charge(um, n);
		if (error != 0) {
			mutex_enter(&ms->ms_lock);
			break;
		}
		mutex_enter(&mirror_lock);
		cuts = mirror_cuts;
		cuts_done = mirror_cuts_done;
		mutex_exit(&mirror_lock);

		error = uvm_pin_getpages(um->um_vm, va + ptoa(i), n,
		    flags | UVM_PIN_MIRROR, pgs, &done);

		left = done;
		mutex_enter(&ms->ms_lock);
		if (um->um_seq == seq && !ms->ms_dead) {
			bool cut;

			/* If not cut now, who cuts looks after us. */
			mutex_enter(&mirror_lock);
			cut = cuts != mirror_cuts;
			mutex_exit(&mirror_lock);
			if (!cut)
				left = mirror_enter_pages(um, first + i, done,
				    flags, pgs);
		}
		mutex_exit(&ms->ms_lock);

		uvm_pin_putpages(pgs, left);
		mirror_uncharge(um, n - (done - left));

		if (error == EAGAIN) {
			/* An object is giving up pages. */
			mutex_enter(&mirror_lock);
			while (mirror_cuts_done == cuts_done)
				cv_wait(&mirror_cuts_cv, &mirror_lock);
			mutex_exit(&mirror_lock);
			error = 0;
		}
		mutex_enter(&ms->ms_lock);
		if (error != 0)
			break;
	}
	n = um->um_npinned;
	mutex_exit(&ms->ms_lock);

	if (n > 0)
		mirror_used(um);
	kmem_free(pgs, pgsize);
	if (new != NULL)
		kmem_free(new, total * sizeof(*new));
	return error;
}

/*
 * Memory is short
 */

/*
 * uvm_mirror_kick: the page daemon needs memory
 *
 * => does not wait for anything.
 */
void
uvm_mirror_kick(void)
{

	if (atomic_load_relaxed(&uvm_mirrored) == 0) {
		mirror_swapped = uvmexp.pgswapout;
		return;
	}
	mutex_enter(&mirror_reclaim_lock);
	mirror_reclaim_run = true;
	cv_signal(&mirror_reclaim_cv);
	mutex_exit(&mirror_reclaim_lock);
}

/*
 * mirror_reclaim_pick: whom to call back
 *
 * => returned with a reference, and off the list until it has pages again.
 */
static struct uvm_mirror *
mirror_reclaim_pick(void)
{
	/* Without swap space only pages of files are of use. */
	const bool noswap = uvm_swapisfull();
	const int now = getticks();
	struct uvm_mirror *um;
	int since;

	mutex_enter(&mirror_lock);
	TAILQ_FOREACH(um, &mirror_lru, um_lru) {
		if (um->um_spared != 0 && now - um->um_spared < 0)
			continue;
		if (atomic_load_relaxed(&um->um_npinned) == 0)
			continue;
		if (noswap && !atomic_load_relaxed(&um->um_objects))
			continue;
		break;
	}
	if (um != NULL) {
		TAILQ_REMOVE(&mirror_lru, um, um_lru);
		um->um_onlru = false;
		uvm_mirror_hold(um);

		/* Twice as long as the last time, if that was not long ago. */
		since = now - um->um_reclaimed;
		if (um->um_backoff == 0 || since < 0 ||
		    since > 4 * MIRROR_BACKOFF_MAX)
			um->um_backoff = MIRROR_BACKOFF_MIN;
		else
			um->um_backoff = MIN(um->um_backoff * 2,
			    MIRROR_BACKOFF_MAX);
		um->um_reclaimed = now;
		um->um_spared = 0;
		um->um_wait = true;
		mirror_reclaims++;
	}
	mutex_exit(&mirror_lock);
	return um;
}

/*
 * mirror_reclaim_want: how many pages mirrors should give back
 *
 * => *debtp is how many they owe for what has been written to swap space.
 */
static long
mirror_reclaim_want(long *debtp)
{
	const u_long mirrored = atomic_load_relaxed(&uvm_mirrored);
	const int swapped = atomic_load_relaxed(&uvmexp.pgswapout);
	const long missing = (long)uvmexp.freetarg -
	    (uvm_availmem(false) + uvmexp.paging);
	/* Not to stop a device for every few pages. */
	const long atleast = MIN(atop(16 * 1024 * 1024), uvmexp.npages / 64);
	int active, inactive;

	uvm_estimatepageable(&active, &inactive);
	*debtp += (uint64_t)(u_int)(swapped - mirror_swapped) * mirrored /
	    MAX(1, active + inactive);
	*debtp = MIN(*debtp, (long)mirrored);
	mirror_swapped = swapped;

	if (missing > 0)
		return MAX(MAX(4 * missing, atleast), *debtp);
	return *debtp >= atleast ? *debtp : 0;
}

/*
 * mirror_reclaim: have the oldest mirrors give back so many pages
 */
static long
mirror_reclaim(long want)
{
	struct uvm_mirror_space *ms;
	struct uvm_mirror *um;
	long got = 0;

	while (got < want && (um = mirror_reclaim_pick()) != NULL) {
		ms = um->um_space;
		mutex_enter(&ms->ms_lock);
		if (!um->um_removed) {
			mirror_enter(ms);
			got += mirror_call(um, um->um_start, um->um_end,
			    UVM_MIRROR_RECLAIM);
			mirror_called(um);
			mirror_exit(ms);
		}
		mutex_exit(&ms->ms_lock);
		uvm_mirror_rele(um);
	}
	return got;
}

static void
mirror_reclaim_thread(void *arg)
{
	long debt = 0, want, got;

	for (;;) {
		mutex_enter(&mirror_reclaim_lock);
		while (!mirror_reclaim_run)
			cv_wait(&mirror_reclaim_cv, &mirror_reclaim_lock);
		mirror_reclaim_run = false;
		mutex_exit(&mirror_reclaim_lock);

		want = mirror_reclaim_want(&debt);
		if (want == 0)
			continue;
		got = mirror_reclaim(want);
		debt = MAX(0, debt - got);

		/* Let the page daemon have a look at those. */
		if (got > 0)
			uvm_kick_pdaemon();
		kpause("mirrpace", false, MAX(1, hz / 10), NULL);
	}
}

SYSCTL_SETUP(sysctl_vm_mirror_setup, "vm.pin.mirrored")
{
	const struct sysctlnode *rnode;

	if (sysctl_createv(clog, 0, NULL, &rnode,
	    CTLFLAG_PERMANENT,
	    CTLTYPE_NODE, "pin",
	    SYSCTL_DESCR("User memory pinned by drivers"),
	    NULL, 0, NULL, 0,
	    CTL_VM, CTL_CREATE, CTL_EOL) != 0)
		return;
	sysctl_createv(clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READONLY,
	    CTLTYPE_LONG, "mirrored",
	    SYSCTL_DESCR("Pages pinned that devices give back when asked to"),
	    NULL, 0, &uvm_mirrored, 0,
	    CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
	    CTLTYPE_LONG, "mirrored_max",
	    SYSCTL_DESCR("Most of those that there can be; 0: three quarters "
		"of memory"),
	    NULL, 0, &mirror_max, 0,
	    CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READONLY,
	    CTLTYPE_LONG, "reclaims",
	    SYSCTL_DESCR("How often devices were asked because memory was "
		"short"),
	    NULL, 0, &mirror_reclaims, 0,
	    CTL_CREATE, CTL_EOL);
}
