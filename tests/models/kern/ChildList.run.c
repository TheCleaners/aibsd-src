/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The list of a process's children, the dead first and in the order in
 * which they died, and p_lastdead (sys/kern/kern_exit.c: proc_addchild,
 * proc_remchild, proc_reparent, proc_changeparent, exit1, proc_free,
 * find_stopped_child, match_process, debugged_child_exists), in every
 * state that any number of calls lead to: fork (fork1, do_posix_spawn),
 * exit, wait, stop and continue (kern_sig.c), and ptrace's
 * trace-me, attach, continue and detach.  The functions are copied with
 * what does not bear on the lists left out; the list is the kernel's
 * TAILQ.
 *
 * Each of them holds proc_lock from its first look at a list to its
 * last change, so that what several threads and processes do is a
 * sequence of whole calls: exit1() from before it gives its children
 * away until it is SZOMB, wait from the scan to the end of the lists'
 * part of proc_free(), which then gives it up to wait for those who hold
 * a reference on the zombie: that is on no list by then, and proc_find()
 * does not find it, so nothing here can come back to it.  wait gives the
 * lock up otherwise only to sleep, and then scans anew.  A sleeper changes nothing, so one of them, any thread of
 * any process with any arguments, stands for all that sleep at a time.
 * A vfork is a fork here: the two differ in what the parent does next.
 *
 * Left out: signal dispositions; options that wait4() does not have; the
 * kinds of id but P_ALL and P_PID, which pass over children as P_PID
 * does; suspendsched(), after which the system stops; the signal an
 * orphaned child asked for (exit_pdeathsig()), which exit1() sends once
 * the child has its new parent: what it can do to the lists and counts
 * is a stop or a continue, which are calls of their own here.
 *
 * Checked after each call (names as in the program):
 *   linked	each process is on the list of its parent, once, and on
 *		no other; the list's links are sound;
 *   deadfirst	no dead child comes after one that is not;
 *   lastdead	p_lastdead is the last dead child, or NULL;
 *   order	the dead are in the order in which they came to this
 *		parent dead: that of their deaths, where one that a
 *		tracer or an exiting parent hands on counts from then;
 *   first	wait returns the first in that order of the dead children
 *		it was asked for, and one if there is one;
 *   count	p_nstopchild is the number of the dead children and of the
 *		stopped ones not yet reported (sys/proc.h);
 *   found	wait reports a stopped or continued child it was asked
 *		for if there is one;
 *   woken	nobody sleeps in wait while there is a child to report
 *		to it.
 *
 * The program tries the code, which must hold, and then variants, each
 * of which must break the property named in runs[]:
 *   old		a dead child goes to the head, as it did before
 *		(also the whole program with -DNO_BARRIER);
 *   dead-reparent  proc_reparent() puts every child at the tail;
 *   lastdead-prev  proc_remchild() leaves p_lastdead alone;
 *   lastdead-back  it clears p_lastdead instead of stepping back;
 *   old-parent	proc_reparent() takes the child off its list after
 *		p_pptr was changed;
 *   stat-first	exit1() moves the child before it marks it dead;
 *   move	exit1() does not move the child;
 *   fork-tail	fork puts the new child at the head, as it did before;
 *   next-saved	exit1() looks for the next orphan after it gave one away;
 *   wait-first	wait returns the last dead child;
 *   wait-count	wait believes p_nstopchild before it looks at the list;
 *   return-wakeup  proc_free() gives a child back without a wakeup;
 *   count-continued  wait takes a continued child off the count, as it
 *		did before;
 *   scan-end	a scan for a continued child ends when the count is 0, as
 *		it did before;
 *   count-fork	a child that starts stopped is counted by who forked, not
 *		by its tracer or init, as it was before;
 *   count-attach  a stopped child that attaching makes one to report
 *		again is not counted, as it was not before;
 *   tracer-wakeup  a tracer that exits gives a child back without a
 *		wakeup, as it did before;
 *   continue-wakeup, attach-wakeup, fork-wakeup  the parent is not woken
 *		for a continued child, one that attaching makes one to
 *		report again, and one that starts stopped, as before.
 * And one property that the code does not have:
 *   "code, strict"  the dead are in the order of the deaths themselves.
 *		They are not: a child that dies while traced comes back
 *		when the tracer has collected it, after those that died
 *		meanwhile, and init gets the dead children of a process
 *		when that exits.
 *
 * usage: ChildList [run [processes]]: one run, with the calls that led
 * to a failure and how often each call and branch was taken.
 */

#ifndef NPROC
#define	NPROC	4		/* init and three more */
#endif

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>

typedef unsigned int u_int;

/* sys/sys/queue.h */
#define	TAILQ_HEAD(name, type)						\
struct name {								\
	struct type *tqh_first;						\
	struct type **tqh_last;						\
}
#define	TAILQ_ENTRY(type)						\
struct {								\
	struct type *tqe_next;						\
	struct type **tqe_prev;						\
}
#define	TAILQ_FIRST(head)		((head)->tqh_first)
#define	TAILQ_END(head)			(NULL)
#define	TAILQ_NEXT(elm, field)		((elm)->field.tqe_next)
#define	TAILQ_PREV(elm, headname, field) \
	(*(((struct headname *)(void *)((elm)->field.tqe_prev))->tqh_last))
#define	TAILQ_EMPTY(head)		(TAILQ_FIRST(head) == TAILQ_END(head))
#define	TAILQ_FOREACH(var, head, field)					\
	for ((var) = ((head)->tqh_first);				\
	    (var) != TAILQ_END(head);					\
	    (var) = ((var)->field.tqe_next))
#define	TAILQ_INIT(head) do {						\
	(head)->tqh_first = TAILQ_END(head);				\
	(head)->tqh_last = &(head)->tqh_first;				\
} while (/*CONSTCOND*/0)
#define	TAILQ_INSERT_HEAD(head, elm, field) do {			\
	if (((elm)->field.tqe_next = (head)->tqh_first) != TAILQ_END(head))\
		(head)->tqh_first->field.tqe_prev =			\
		    &(elm)->field.tqe_next;				\
	else								\
		(head)->tqh_last = &(elm)->field.tqe_next;		\
	(head)->tqh_first = (elm);					\
	(elm)->field.tqe_prev = &(head)->tqh_first;			\
} while (/*CONSTCOND*/0)
#define	TAILQ_INSERT_TAIL(head, elm, field) do {			\
	(elm)->field.tqe_next = TAILQ_END(head);			\
	(elm)->field.tqe_prev = (head)->tqh_last;			\
	*(head)->tqh_last = (elm);					\
	(head)->tqh_last = &(elm)->field.tqe_next;			\
} while (/*CONSTCOND*/0)
#define	TAILQ_INSERT_AFTER(head, listelm, elm, field) do {		\
	if (((elm)->field.tqe_next = (listelm)->field.tqe_next) != 	\
	    TAILQ_END(head))						\
		(elm)->field.tqe_next->field.tqe_prev = 		\
		    &(elm)->field.tqe_next;				\
	else								\
		(head)->tqh_last = &(elm)->field.tqe_next;		\
	(listelm)->field.tqe_next = (elm);				\
	(elm)->field.tqe_prev = &(listelm)->field.tqe_next;		\
} while (/*CONSTCOND*/0)
#define	TAILQ_REMOVE(head, elm, field) do {				\
	if (((elm)->field.tqe_next) != TAILQ_END(head))			\
		(elm)->field.tqe_next->field.tqe_prev = 		\
		    (elm)->field.tqe_prev;				\
	else								\
		(head)->tqh_last = (elm)->field.tqe_prev;		\
	*(elm)->field.tqe_prev = (elm)->field.tqe_next;			\
} while (/*CONSTCOND*/0)

/* SFREE: no process; the rest as in sys/sys/proc.h */
enum { SFREE, SIDL, SACTIVE, SDYING, SSTOP, SZOMB, SDEAD };

#define	PSL_TRACED	1
#define	PSL_CHTRACED	2

enum { XNONE, XSTOP, XCONT };		/* p_xsig */

struct proc {
	int		p_stat;
	int		p_slflag;
	int		p_continued;	/* PS_CONTINUED */
	int		p_waited;
	int		p_xsig;
	u_int		p_nstopchild;
	struct proc	*p_pptr;
	struct proc	*p_opptr;
	TAILQ_ENTRY(proc) p_sibling;
	TAILQ_HEAD(proc_children, proc) p_children;
	struct proc	*p_lastdead;
	/* what the kernel does not keep */
	int		died;		/* when it died */
	int		came;		/* when it came to its parent, dead */
};

static struct proc proc[NPROC];
#define	initproc	(&proc[0])
#define	DEAD(p)		((p)->p_stat == SZOMB || (p)->p_stat == SDEAD)

static int now;			/* the time, for died and came */

/* options of wait, as wait4() gives them */
#define	O_STOPPED	1	/* WUNTRACED; WTRAPPED is always given */
#define	O_CONTINUED	2
#define	O_NOWAIT	4
#define	O_MAX		7

/* the thread that sleeps in wait: its process, child or NULL, options */
static struct proc *sl_proc, *sl_child;
static int sl_opt;

#define	A_MAX		7

enum { CODE, OLD, DEAD_REPARENT, LASTDEAD_PREV, LASTDEAD_BACK, OLD_PARENT,
    STAT_FIRST, MOVE, FORK_TAIL, NEXT_SAVED, WAIT_FIRST, WAIT_COUNT,
    RETURN_WAKEUP, COUNT_CONTINUED, SCAN_END, COUNT_FORK, COUNT_ATTACH,
    TRACER_WAKEUP, CONTINUE_WAKEUP, ATTACH_WAKEUP, FORK_WAKEUP };
static int variant, check_strict;
static int nproc;		/* how many of the slots are used */
/* only tracers stop a process, and nobody sleeps */
static int plain;
#define	NO_OLD_HEAD		(variant == OLD)
#define	NO_DEAD_REPARENT	(variant == DEAD_REPARENT)
#define	NO_LASTDEAD_PREV	(variant == LASTDEAD_PREV)
#define	NO_LASTDEAD_BACK	(variant == LASTDEAD_BACK)
#define	NO_OLD_PARENT		(variant == OLD_PARENT)
#define	NO_STAT_FIRST		(variant == STAT_FIRST)
#define	NO_MOVE			(variant == MOVE)
#define	NO_FORK_TAIL		(variant == FORK_TAIL)
#define	NO_NEXT_SAVED		(variant == NEXT_SAVED)
#define	NO_WAIT_FIRST		(variant == WAIT_FIRST)
#define	NO_WAIT_COUNT		(variant == WAIT_COUNT)
#define	NO_RETURN_WAKEUP	(variant == RETURN_WAKEUP)
#define	NO_COUNT_CONTINUED	(variant == COUNT_CONTINUED)
#define	NO_SCAN_END		(variant == SCAN_END)
#define	NO_COUNT_FORK		(variant == COUNT_FORK)
#define	NO_COUNT_ATTACH		(variant == COUNT_ATTACH)
#define	NO_TRACER_WAKEUP	(variant == TRACER_WAKEUP)
#define	NO_CONTINUE_WAKEUP	(variant == CONTINUE_WAKEUP)
#define	NO_ATTACH_WAKEUP	(variant == ATTACH_WAKEUP)
#define	NO_FORK_WAKEUP		(variant == FORK_WAKEUP)

static void failed(const char *);
static unsigned long cover[22];
#define	COVER(n)	(cover[n]++)
#define	CHECK(c, name)	do { if (!(c)) failed(name); } while (0)

static void
cv_broadcast(struct proc *p)
{

	if (sl_proc == p) {
		COVER(0);
		sl_proc = NULL;
	}
}

static void
proc_addchild(struct proc *parent, struct proc *child)
{

	if (child->p_stat != SZOMB && child->p_stat != SDEAD) {
		if (NO_FORK_TAIL) {
			if (child->p_stat == SIDL) {
				TAILQ_INSERT_HEAD(&parent->p_children, child,
				    p_sibling);
				return;
			}
		}
		TAILQ_INSERT_TAIL(&parent->p_children, child, p_sibling);
		return;
	}
	child->came = ++now;
	if (NO_OLD_HEAD) {
		TAILQ_INSERT_HEAD(&parent->p_children, child, p_sibling);
		if (parent->p_lastdead == NULL)
			parent->p_lastdead = child;
	} else {
		if (parent->p_lastdead == NULL) {
			COVER(1);
			TAILQ_INSERT_HEAD(&parent->p_children, child,
			    p_sibling);
		} else {
			COVER(2);
			TAILQ_INSERT_AFTER(&parent->p_children,
			    parent->p_lastdead, child, p_sibling);
		}
		parent->p_lastdead = child;
	}
}

static void
proc_remchild(struct proc *parent, struct proc *child)
{

	if (NO_LASTDEAD_BACK) {
		if (parent->p_lastdead == child)
			parent->p_lastdead = NULL;
	} else {
		if (!NO_LASTDEAD_PREV && parent->p_lastdead == child) {
			parent->p_lastdead = TAILQ_PREV(child, proc_children,
			    p_sibling);
			COVER(parent->p_lastdead != NULL ? 3 : 4);
		}
	}
	TAILQ_REMOVE(&parent->p_children, child, p_sibling);
}

static void
proc_reparent(struct proc *child, struct proc *parent)
{

	if (child->p_pptr == parent) {
		COVER(5);
		return;
	}

	if (child->p_stat == SZOMB || child->p_stat == SDEAD ||
	    (child->p_stat == SSTOP && !child->p_waited)) {
		COVER(child->p_stat == SSTOP ? 6 : 7);
		child->p_pptr->p_nstopchild--;
		parent->p_nstopchild++;
	}

	if (NO_OLD_PARENT) {
		child->p_pptr = parent;
	}
	proc_remchild(child->p_pptr, child);
	if (NO_DEAD_REPARENT) {
		child->came = ++now;
		TAILQ_INSERT_TAIL(&parent->p_children, child, p_sibling);
	} else {
		proc_addchild(parent, child);
	}
	child->p_pptr = parent;
}

static void
proc_changeparent(struct proc *t, struct proc *p)
{

	t->p_slflag |= PSL_TRACED;
	t->p_opptr = t->p_pptr;
	if (t->p_pptr == p)
		return;
	t->p_pptr->p_slflag |= PSL_CHTRACED;
	proc_reparent(t, p);
}

/*
 * proc_stop_done, and issignal before it.  A traced process stops for
 * any signal, also SIGCONT, and PS_CONTINUED stays as it was.
 */
static void
proc_stop(struct proc *p, int xsig)
{

	if ((p->p_slflag & PSL_TRACED) == 0)
		p->p_continued = 0;
	p->p_xsig = xsig;
	p->p_stat = SSTOP;
	p->p_waited = 0;
	p->p_pptr->p_nstopchild++;
	cv_broadcast(p->p_pptr);
}

/*
 * kpsignal2, SIGCONT or SIGKILL to a stopped process.  Neither a full
 * queue nor a failed allocation refuses them (sigrefusable), so the path
 * is never left half done.
 */
static void
proc_cont(struct proc *p, int kill)
{

	if (p->p_stat == SSTOP && !p->p_waited)
		p->p_pptr->p_nstopchild--;
	p->p_stat = SACTIVE;
	if (!kill) {
		p->p_xsig = XCONT;
		p->p_continued = 1;
		if (!NO_CONTINUE_WAKEUP) {
			cv_broadcast(p->p_pptr);
		}
	}
}

/*
 * fork1, do_posix_spawn.  nowait: FORK_NOWAIT; traced: the debugger
 * follows forks; stopped: PS_STOPFORK.
 */
static void
op_fork(struct proc *p1, struct proc *p2, int nowait, int traced, int stopped)
{
	struct proc *parent = nowait ? initproc : p1;

	p2->p_stat = SIDL;
	p2->p_slflag = p2->p_continued = p2->p_waited = 0;
	p2->p_xsig = XNONE;
	p2->p_nstopchild = 0;
	p2->p_opptr = NULL;
	p2->died = p2->came = 0;
	p2->p_pptr = parent;
	TAILQ_INIT(&p2->p_children);
	p2->p_lastdead = NULL;

	proc_addchild(parent, p2);
	if (traced)
		proc_changeparent(p2, p1->p_pptr);
	if (stopped) {
		p2->p_stat = SSTOP;
		p2->p_waited = 0;
		if (NO_COUNT_FORK) {
			p1->p_nstopchild++;
		} else {
			p2->p_pptr->p_nstopchild++;
		}
		if (!NO_FORK_WAKEUP) {
			cv_broadcast(p2->p_pptr);
		}
	} else
		p2->p_stat = SACTIVE;
}

static void
op_exit(struct proc *p)
{
	struct proc *child, *next_child, *old_parent;
	int wakeinit, i;

	if (sl_proc == p)
		sl_proc = NULL;		/* its threads are gone */

	/* a stopped process is killed */
	if (p->p_stat == SSTOP)
		proc_cont(p, 1);
	p->p_stat = SDYING;

	if (p->p_slflag & PSL_CHTRACED) {
		for (i = 0; i < NPROC; i++)
			if (proc[i].p_opptr == p) {
				COVER(8);
				proc[i].p_opptr = NULL;
			}
	}

	child = TAILQ_FIRST(&p->p_children);
	wakeinit = (child != NULL);
	for (; child != NULL; child = next_child) {
		next_child = TAILQ_NEXT(child, p_sibling);
		if (child->p_slflag & PSL_TRACED) {
			child->p_slflag &= ~PSL_TRACED;
			if (child->p_opptr != child->p_pptr) {
				struct proc *t = child->p_opptr;

				COVER(DEAD(child) ? 9 : 10);
				proc_reparent(child, t ? t : initproc);
				if (t != NULL && !NO_TRACER_WAKEUP) {
					cv_broadcast(t);
				}
				child->p_opptr = NULL;
			} else
				proc_reparent(child, initproc);
			/* killproc(): SIGKILL, for a zombie nothing */
			if (child->p_stat == SSTOP)
				proc_cont(child, 1);
		} else {
			COVER(DEAD(child) ? 11 : 12);
			proc_reparent(child, initproc);
		}
		if (NO_NEXT_SAVED) {
			next_child = TAILQ_NEXT(child, p_sibling);
		}
	}

	old_parent = p->p_pptr;
	if (!NO_STAT_FIRST) {
		p->p_stat = SDEAD;
	}
	p->died = ++now;
	if (!NO_WAIT_COUNT) {
		old_parent->p_nstopchild++;
	}
	if (!NO_MOVE) {
		proc_remchild(old_parent, p);
		proc_addchild(old_parent, p);
	}
	p->p_stat = SDEAD;

	p->p_stat = SZOMB;
	cv_broadcast(p->p_pptr);
	if (wakeinit)
		cv_broadcast(initproc);
}

static void
proc_free(struct proc *p)
{
	struct proc *parent = p->p_pptr;

	if ((p->p_slflag & PSL_TRACED) != 0 && p->p_opptr != parent) {
		p->p_slflag &= ~PSL_TRACED;
		COVER(p->p_opptr == NULL ? 15 : 16);
		parent = (p->p_opptr == NULL) ? initproc : p->p_opptr;
		proc_reparent(p, parent);
		p->p_opptr = NULL;
		if (!NO_RETURN_WAKEUP) {
			cv_broadcast(parent);
		}
		return;
	}

	parent->p_nstopchild--;
	proc_remchild(parent, p);
	p->p_stat = SFREE;
	p->p_pptr = p->p_opptr = NULL;
	p->p_slflag = p->p_continued = p->p_waited = 0;
	p->p_xsig = XNONE;
	p->p_nstopchild = 0;
	p->died = p->came = 0;
}

static int
debugged_child_exists(struct proc *id, struct proc *parent)
{
	int i;

	if (id != NULL)
		return id->p_stat != SFREE && id->p_opptr == parent;
	for (i = 0; i < NPROC; i++)
		if (proc[i].p_stat != SFREE && proc[i].p_opptr == parent)
			return 1;
	return 0;
}

/*
 * One scan of find_stopped_child, for any child (id NULL, P_ALL) or for
 * one (P_PID).  -1: ECHILD; 0: to sleep, or with WNOHANG to return 0;
 * 1: *child_p.
 */
static int
find_stopped_child(struct proc *parent, struct proc *id, int options,
    struct proc **child_p)
{
	struct proc *child;
	int error = 1;			/* ECHILD */

	if (NO_WAIT_COUNT) {
		if (parent->p_nstopchild == 0 &&
		    !TAILQ_EMPTY(&parent->p_children))
			return 0;
	}
	TAILQ_FOREACH(child, &parent->p_children, p_sibling) {
		int rv = 1;

		/* match_process */
		if (id != NULL) {
			if (child != id) {
				child = id;
				if (id->p_stat == SFREE ||
				    id->p_stat == SIDL ||
				    id->p_pptr != parent) {
					child = NULL;
					break;
				}
			}
			rv = 2;
		}
		error = 0;
		if (child->p_stat == SZOMB) {
			if (NO_WAIT_FIRST) {
				if (id == NULL && parent->p_lastdead != NULL)
					child = parent->p_lastdead;
			}
			break;
		}

		if ((options & O_CONTINUED) != 0 && child->p_stat != SSTOP &&
		    child->p_xsig == XCONT && child->p_continued) {
			COVER(17);
			if ((options & O_NOWAIT) == 0) {
				child->p_continued = 0;
				if (NO_COUNT_CONTINUED) {
					parent->p_nstopchild--;
				}
			}
			break;
		}
		if (child->p_stat == SSTOP && child->p_waited == 0 &&
		    ((child->p_slflag & PSL_TRACED) ||
		    (options & O_STOPPED))) {
			COVER(18);
			if ((options & O_NOWAIT) == 0) {
				child->p_waited = 1;
				parent->p_nstopchild--;
			}
			break;
		}
		if ((parent->p_nstopchild == 0 &&
		    ((options & O_CONTINUED) == 0 || NO_SCAN_END)) || rv == 2) {
			child = NULL;
			break;
		}
	}

	if (child == NULL && error != 0 &&
	    (parent->p_slflag & PSL_CHTRACED) &&
	    debugged_child_exists(id, parent)) {
		COVER(19);
		error = 0;
	}
	*child_p = child;
	if (child != NULL)
		return 1;
	return error != 0 ? -1 : 0;
}

/* Is there something to report of p to a wait of parent? */
#define	MATCH(p, parent, id)						\
	((p)->p_stat != SFREE && (p)->p_pptr == (parent) &&		\
	((id) == NULL || (id) == (p)))
#define	STOPPED(p, opt)							\
	((p)->p_stat == SSTOP && !(p)->p_waited &&			\
	(((p)->p_slflag & PSL_TRACED) || ((opt) & O_STOPPED)))
#define	CONTINUED(p, opt)						\
	(((opt) & O_CONTINUED) && !DEAD(p) && (p)->p_stat != SSTOP &&	\
	(p)->p_continued && (p)->p_xsig == XCONT)

static void
op_wait(struct proc *p, struct proc *id, int options)
{
	struct proc *child = NULL, *want = NULL;
	int i, rv, other = 0;	/* found */

	for (i = 0; i < NPROC; i++) {
		struct proc *q = &proc[i];

		if (!MATCH(q, p, id))
			continue;
		if (DEAD(q) && (want == NULL || q->came < want->came))
			want = q;
		if (STOPPED(q, options) || CONTINUED(q, options))
			other = 1;
	}

	rv = find_stopped_child(p, id, options, &child);
	CHECK(want == NULL || (rv == 1 && child == want), "first");
	CHECK(rv == 1 || !other, "found");
	if (rv == 1) {
		if (child->p_stat == SZOMB && (options & O_NOWAIT) == 0)
			proc_free(child);
	} else if (rv == 0 && !plain) {
		/* cv_wait_sig(&parent->p_waitcv, &proc_lock) */
		sl_proc = p;
		sl_child = id;
		sl_opt = options & ~O_NOWAIT;
	}
}

static void
check(void)
{
	int i, j, n, count, seen[NPROC] = { 0 };

	for (i = 0; i < NPROC; i++) {
		struct proc *p = &proc[i], *c, *last = NULL;
		struct proc **prev = &p->p_children.tqh_first;
		int live = 0;

		if (p->p_stat == SFREE)
			continue;
		if (DEAD(p)) {
			CHECK(TAILQ_EMPTY(&p->p_children), "linked");
			continue;
		}
		count = 0;
		n = 0;
		for (c = TAILQ_FIRST(&p->p_children); c != NULL && n < NPROC;
		    c = TAILQ_NEXT(c, p_sibling), n++) {
			CHECK(c->p_pptr == p && c->p_stat != SFREE &&
			    c->p_sibling.tqe_prev == prev, "linked");
			prev = &c->p_sibling.tqe_next;
			seen[c - proc]++;
			if (DEAD(c)) {
				CHECK(!live, "deadfirst");
				CHECK(last == NULL || last->came < c->came,
				    "order");
				if (check_strict) {
					CHECK(last == NULL ||
					    last->died < c->died, "strict");
				}
				last = c;
				count++;
			} else {
				live = 1;
				if (c->p_stat == SSTOP && !c->p_waited)
					count++;
			}
		}
		CHECK(c == NULL && p->p_children.tqh_last == prev, "linked");
		CHECK(p->p_lastdead == last, "lastdead");
		CHECK(p->p_nstopchild == (u_int)count, "count");
	}
	for (j = 1; j < NPROC; j++)
		CHECK(seen[j] == (proc[j].p_stat != SFREE), "linked");

	if (sl_proc != NULL) {
		for (j = 1; j < NPROC; j++) {
			if (!MATCH(&proc[j], sl_proc, sl_child))
				continue;
			CHECK(!DEAD(&proc[j]) && !STOPPED(&proc[j], sl_opt) &&
			    !CONTINUED(&proc[j], sl_opt), "woken");
		}
	}
}

static void
init(void)
{

	TAILQ_INIT(&initproc->p_children);
	initproc->p_stat = SACTIVE;
}

#define	RUNS(p)		((p)->p_stat == SACTIVE)

/* One call, by a process that runs; 0 if it is not one it may make. */
#define	NOP	8
static int
call(int op, int a, int b, int arg)
{
	struct proc *p = &proc[a], *q = &proc[b];
	int i;

	switch (op) {
	case 0:				/* arg: nowait, traced, stopped */
		if (!RUNS(p) || q->p_stat != SFREE || arg > 7 || b >= nproc ||
		    ((arg & 2) && !(p->p_slflag & PSL_TRACED)) ||
		    ((arg & 4) && (plain || p == initproc)))
			return 0;
		/* the slots are alike: the first that is free */
		for (i = 1; i < b; i++)
			if (proc[i].p_stat == SFREE)
				return 0;
		op_fork(p, q, arg & 1, arg & 2, arg & 4);
		return 1;
	case 1:
		if (p == initproc || b != 0 || arg != 0 ||
		    (!RUNS(p) && p->p_stat != SSTOP))
			return 0;
		op_exit(p);
		return 1;
	case 2:				/* b 0: any child */
		if (!RUNS(p) || (a == b && b != 0))
			return 0;
		op_wait(p, b == 0 ? NULL : q, arg);
		return 1;
	case 3:				/* stop; arg: by SIGCONT, traced */
		if (plain || p == initproc || !RUNS(p) || b != 0 || arg > 1 ||
		    (arg == 1 && !(p->p_slflag & PSL_TRACED)))
			return 0;
		proc_stop(p, arg ? XCONT : XSTOP);
		return 1;
	case 4:				/* SIGCONT; none if traced */
		if (p->p_stat != SSTOP || (p->p_slflag & PSL_TRACED) ||
		    b != 0 || arg != 0)
			return 0;
		proc_cont(p, 0);
		return 1;
	case 5:				/* PT_TRACE_ME */
		if (!RUNS(p) || p == initproc || p->p_pptr == initproc ||
		    (p->p_slflag & PSL_TRACED) || b != 0 || arg != 0)
			return 0;
		p->p_slflag |= PSL_TRACED;
		p->p_opptr = p->p_pptr;
		return 1;
	case 6:				/* PT_ATTACH; the SIGSTOP it sends */
		if (!RUNS(p) || p == initproc || p == q || q == initproc ||
		    (!RUNS(q) && q->p_stat != SSTOP) ||
		    (q->p_slflag & PSL_TRACED) || arg != 0)
			return 0;
		proc_changeparent(q, p);
		if (q->p_stat == SSTOP) {	/* ptrace_sendsig */
			if (q->p_waited && !NO_COUNT_ATTACH)
				q->p_pptr->p_nstopchild++;
			q->p_xsig = XSTOP;
			q->p_waited = 0;
			if (!NO_ATTACH_WAKEUP) {
				cv_broadcast(p);
			}
		} else
			proc_stop(q, XSTOP);
		return 1;
	case 7:				/* PT_DETACH, PT_CONTINUE */
		if (!RUNS(p) || p == q || !(q->p_slflag & PSL_TRACED) ||
		    q->p_pptr != p || q->p_stat != SSTOP || !q->p_waited ||
		    arg > 1)
			return 0;
		if (arg == 0) {
			q->p_slflag &= ~PSL_TRACED;
			if (q->p_opptr != q->p_pptr) {
				struct proc *pp = q->p_opptr;

				COVER(pp ? 20 : 21);
				proc_reparent(q, pp ? pp : initproc);
			}
			q->p_opptr = NULL;
		}
		q->p_xsig = XNONE;
		if (!q->p_waited)		/* proc_unstop */
			q->p_pptr->p_nstopchild--;
		q->p_stat = SACTIVE;
		return 1;
	}
	return 0;
}

/* A state: what the calls depend on, the times by their order. */
#define	PST	(12 + NPROC)
struct state {
	signed char	b[NPROC * PST + 3];
};
struct node {
	struct state	s;
	int		from;
	short		op, a, b, arg;
};
#define	MAXNODES	(1 << 26)
static struct node *nodes;
static int nnodes, curnode, *table;
static size_t tablesize;
static int cop, ca, cb, carg;
static struct state cs;

#define	IDX(p)	((signed char)((p) == NULL ? -1 : (p) - proc))
#define	PTR(i)	((i) < 0 ? NULL : &proc[i])

static void
save(struct state *s)
{
	int i, j, n;

	memset(s, 0, sizeof(*s));
	for (i = 0; i < NPROC; i++) {
		signed char *b = &s->b[i * PST];
		struct proc *p = &proc[i], *c;

		if ((b[0] = p->p_stat) == SFREE)
			continue;
		b[1] = p->p_slflag;
		b[3] = p->p_stat == SSTOP && p->p_waited;
		if (!DEAD(p) && p->p_continued) {
			b[2] |= 1;
			b[4] = p->p_xsig;
		}
		b[5] = DEAD(p) ? 0 : p->p_nstopchild;
		b[6] = IDX(p->p_pptr);
		b[7] = IDX(p->p_opptr);
		b[8] = IDX(p->p_lastdead);
		for (j = 0; DEAD(p) && j < NPROC; j++) {
			if (check_strict) {
				b[9] += proc[j].died <= p->died &&
				    DEAD(&proc[j]);
			}
			b[10] += proc[j].came <= p->came && DEAD(&proc[j]);
		}
		n = 0;
		if (!DEAD(p))
			TAILQ_FOREACH(c, &p->p_children, p_sibling)
				b[12 + n++] = c - proc;
		b[11] = n;
	}
	s->b[NPROC * PST] = IDX(sl_proc);
	if (sl_proc != NULL) {
		s->b[NPROC * PST + 1] = IDX(sl_child);
		s->b[NPROC * PST + 2] = sl_opt;
	}
}

static void
load(const struct state *s)
{
	int i, j;

	memset(proc, 0, sizeof(proc));
	now = NPROC;
	for (i = 0; i < NPROC; i++) {
		const signed char *b = &s->b[i * PST];
		struct proc *p = &proc[i];

		if ((p->p_stat = b[0]) == SFREE)
			continue;
		p->p_slflag = b[1];
		p->p_continued = b[2] & 1;
		p->p_waited = b[3];
		p->p_xsig = b[4];
		p->p_nstopchild = b[5];
		p->p_pptr = PTR(b[6]);
		p->p_opptr = PTR(b[7]);
		p->p_lastdead = PTR(b[8]);
		p->died = b[9];
		p->came = b[10];
		TAILQ_INIT(&p->p_children);
		for (j = 0; j < b[11]; j++)
			TAILQ_INSERT_TAIL(&p->p_children, &proc[b[12 + j]],
			    p_sibling);
	}
	sl_proc = PTR(s->b[NPROC * PST]);
	sl_child = sl_proc ? PTR(s->b[NPROC * PST + 1]) : NULL;
	sl_opt = s->b[NPROC * PST + 2];
}

static void
visit(void)
{
	const unsigned char *u = (const unsigned char *)&cs;
	unsigned long h = 14695981039346656037ul;
	size_t i;

	save(&cs);
	for (i = 0; i < sizeof(cs); i++)
		h = (h ^ u[i]) * 1099511628211ul;
	for (h ^= h >> 29;; h++) {
		int *t = &table[h & (tablesize - 1)];

		if (*t == 0) {
			if (nnodes == MAXNODES ||
			    (size_t)nnodes == tablesize / 2) {
				printf("too many states\n");
				exit(2);
			}
			nodes[nnodes] = (struct node){ cs, curnode,
			    cop, ca, cb, carg };
			*t = ++nnodes;
			return;
		}
		if (memcmp(&nodes[*t - 1].s, &cs, sizeof(cs)) == 0)
			return;
	}
}

static const char *const names[] = { "fork", "exit", "wait", "stop",
	"continue", "traceme", "attach", "detach/ptcont" };

static void
path(int n)
{

	if (n <= 0)
		return;
	path(nodes[n].from);
	printf("  %s %d %d %d\n", names[nodes[n].op], nodes[n].a, nodes[n].b,
	    nodes[n].arg);
}

static const char *what;	/* the assertion that failed */
static jmp_buf out;
static int verbose;

static void
failed(const char *name)
{

	what = name;
	if (verbose) {
		printf("%s:\n", name);
		path(curnode);
		printf("  %s %d %d %d\n", names[cop], ca, cb, carg);
	}
	longjmp(out, 1);
}

static unsigned long taken[NOP];
static int depth;

/* Visit every state; the name of the assertion that fails, or NULL. */
static const char *
explore(void)
{
	static int done, level, i;

	memset(table, 0, tablesize * sizeof(*table));
	memset(proc, 0, sizeof(proc));
	sl_proc = NULL;
	nnodes = curnode = 0;
	init();
	visit();
	if (setjmp(out))
		return what;
	for (done = depth = 0; done < nnodes; depth++) {
		for (level = nnodes; done < level; done++) {
			curnode = done;
			load(&nodes[done].s);
			for (i = 0; i < NOP * NPROC * NPROC * (A_MAX + 1);
			    i++) {
				cop = i / (NPROC * NPROC * (A_MAX + 1));
				ca = i / (NPROC * (A_MAX + 1)) % NPROC;
				cb = i / (A_MAX + 1) % NPROC;
				carg = i % (A_MAX + 1);
				if (!call(cop, ca, cb, carg))
					continue;
				taken[cop]++;
				check();
				visit();
				load(&nodes[done].s);
			}
		}
	}
	return NULL;
}

static const struct {
	const char	*name;
	int		variant, strict;
	const char	*breaks;	/* NULL: must hold */
	int		nproc, plain;
} runs[] = {
	{ "code", CODE, 0, NULL, 3, 0 },
	{ "code, plain", CODE, 0, NULL, NPROC, 1 },
	{ "old", OLD, 0, "order", NPROC, 0 },
	{ "dead-reparent", DEAD_REPARENT, 0, "order", NPROC, 0 },
	{ "lastdead-prev", LASTDEAD_PREV, 0, "lastdead", NPROC, 0 },
	{ "lastdead-back", LASTDEAD_BACK, 0, "lastdead", NPROC, 0 },
	{ "old-parent", OLD_PARENT, 0, "linked", NPROC, 0 },
	{ "stat-first", STAT_FIRST, 0, "lastdead", NPROC, 0 },
	{ "move", MOVE, 0, "lastdead", NPROC, 0 },
	{ "fork-tail", FORK_TAIL, 0, "deadfirst", NPROC, 0 },
	{ "next-saved", NEXT_SAVED, 0, "linked", NPROC, 0 },
	{ "wait-first", WAIT_FIRST, 0, "first", NPROC, 0 },
	{ "wait-count", WAIT_COUNT, 0, "count", NPROC, 0 },
	{ "return-wakeup", RETURN_WAKEUP, 0, "woken", NPROC, 0 },
	{ "count-continued", COUNT_CONTINUED, 0, "count", NPROC, 0 },
	{ "scan-end", SCAN_END, 0, "found", NPROC, 0 },
	{ "count-fork", COUNT_FORK, 0, "count", NPROC, 0 },
	{ "count-attach", COUNT_ATTACH, 0, "count", NPROC, 0 },
	{ "tracer-wakeup", TRACER_WAKEUP, 0, "woken", NPROC, 0 },
	{ "continue-wakeup", CONTINUE_WAKEUP, 0, "woken", NPROC, 0 },
	{ "attach-wakeup", ATTACH_WAKEUP, 0, "woken", NPROC, 0 },
	{ "fork-wakeup", FORK_WAKEUP, 0, "woken", NPROC, 0 },
	{ "code, strict", CODE, 1, "strict", NPROC, 0 },
};
#define	NRUNS	(sizeof(runs) / sizeof(runs[0]))

int
main(int argc, char **argv)
{
	size_t i;
	int j;

	/* with an argument: that run only, and what it did */
	verbose = argc > 1;
	nodes = malloc(MAXNODES * sizeof(*nodes));
	tablesize = argc > 1 ? 1 << 27 : 1 << 22;
	table = malloc(tablesize * sizeof(*table));
	if (nodes == NULL || table == NULL) {
		printf("no memory\n");
		return 2;
	}
	for (i = 0; i < NRUNS; i++) {
		const char *got;

		if (verbose && strcmp(argv[1], runs[i].name) != 0)
			continue;
		variant = runs[i].variant;
#ifdef NO_BARRIER
		if (variant == CODE)
			variant = OLD;	/* the list as it was */
#endif
		check_strict = runs[i].strict;
		plain = runs[i].plain;
		nproc = argc > 2 ? atoi(argv[2]) : runs[i].nproc;
		got = explore();
		if (verbose) {
			printf("%d states, depth %d\ncalls:", nnodes, depth);
			for (j = 0; j < NOP; j++)
				printf(" %s %lu", names[j], taken[j]);
			printf("\nbranches:");
			for (j = 0; j < 22; j++)
				printf(" %d:%lu", j, cover[j]);
			printf("\n");
		}
		if ((got == NULL) != (runs[i].breaks == NULL) ||
		    (got != NULL && strcmp(got, runs[i].breaks) != 0)) {
			printf("%s: %s\n", runs[i].name,
			    got == NULL ? "holds" : got);
			return 1;
		}
	}
	printf("ok\n");
	return 0;
}
