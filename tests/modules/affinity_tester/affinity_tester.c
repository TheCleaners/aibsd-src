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
 * Tests of lwp_setaffinity(9), run in the kernel: writing a test's
 * name to kern.affinity_tester.run runs it; the write fails when the
 * test does and kern.affinity_tester.result says where.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/condvar.h>
#include <sys/cpu.h>
#include <sys/kcpuset.h>
#include <sys/kthread.h>
#include <sys/lwp.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/pset.h>
#include <sys/sched.h>
#include <sys/sysctl.h>

#include "../h_tester_run.h"

MODULE(MODULE_CLASS_MISC, affinity_tester, NULL);

#define	_STR(x)	#x
#define	STR(x)	_STR(x)
#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" STR(__LINE__) ": " #cond;	      \
	} while (0)

static char result[160];
static struct sysctllog *clog;
static kmutex_t run_lock;

static bool
usable(struct cpu_info *ci)
{

	return (ci->ci_schedstate.spc_flags & SPCF_OFFLINE) == 0 &&
	    ci->ci_schedstate.spc_psid == PS_NONE;
}

/* The last usable CPU: least likely the one the test starts on. */
static struct cpu_info *
last_usable(void)
{
	struct cpu_info *ci, *target = NULL;
	CPU_INFO_ITERATOR cii;

	for (CPU_INFO_FOREACH(cii, ci)) {
		if (usable(ci))
			target = ci;
	}
	return target;
}

/*
 * A thread that restricts itself is on a CPU of the set after its next
 * switch and stays there.
 */
static const char *
test_self(void)
{
	struct cpu_info *ci;
	CPU_INFO_ITERATOR cii;
	kcpuset_t *set;
	int i;

	kcpuset_create(&set, true);
	for (CPU_INFO_FOREACH(cii, ci)) {
		if (!usable(ci))
			continue;
		kcpuset_zero(set);
		kcpuset_set(set, cpu_index(ci));
		CHECK(lwp_setaffinity(curlwp, set) == 0);
		yield();
		for (i = 0; i < 10; i++) {
			CHECK(curcpu() == ci);
			kpause("afftest", false, 1, NULL);
		}
	}

	/* An empty set and no set both lift the restriction. */
	CHECK(curlwp->l_affinity != NULL);
	kcpuset_zero(set);
	CHECK(lwp_setaffinity(curlwp, set) == 0);
	CHECK(curlwp->l_affinity == NULL);
	kcpuset_set(set, cpu_index(last_usable()));
	CHECK(lwp_setaffinity(curlwp, set) == 0);
	CHECK(curlwp->l_affinity != NULL);
	CHECK(lwp_setaffinity(curlwp, NULL) == 0);
	CHECK(curlwp->l_affinity == NULL);

	/* The set was copied. */
	kcpuset_destroy(set);
	return NULL;
}

struct sleeper {
	kmutex_t	lock;
	kcondvar_t	cv;
	struct cpu_info	*target;
	u_int		go;		/* wakeups asked for */
	u_int		seen;		/* wakeups taken */
	u_int		elsewhere;
	bool		asleep;
	bool		done;
};

static void
sleeper_thread(void *arg)
{
	struct sleeper *s = arg;

	mutex_enter(&s->lock);
	for (;;) {
		if (curcpu() != s->target && s->seen > 0)
			s->elsewhere++;
		s->asleep = true;
		cv_broadcast(&s->cv);
		while (s->go == s->seen && !s->done)
			cv_wait(&s->cv, &s->lock);
		s->asleep = false;
		if (s->done)
			break;
		s->seen++;
	}
	mutex_exit(&s->lock);
	kthread_exit(0);
}

/*
 * A sleeping thread that another thread restricts wakes up on a CPU of
 * the set, every time.
 */
static const char *
test_other(void)
{
	struct sleeper s;
	kcpuset_t *set;
	lwp_t *l;
	u_int i, elsewhere;
	int error;

	memset(&s, 0, sizeof(s));
	mutex_init(&s.lock, MUTEX_DEFAULT, IPL_NONE);
	cv_init(&s.cv, "afftest");
	s.target = last_usable();
	kcpuset_create(&set, true);
	kcpuset_set(set, cpu_index(s.target));

	error = kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_MUSTJOIN,
	    NULL, sleeper_thread, &s, &l, "afftest");
	CHECK(error == 0);
	mutex_enter(&s.lock);
	while (!s.asleep)
		cv_wait(&s.cv, &s.lock);
	mutex_exit(&s.lock);

	error = lwp_setaffinity(l, set);
	kcpuset_destroy(set);

	mutex_enter(&s.lock);
	for (i = 0; error == 0 && i < 50; i++) {
		s.go++;
		cv_broadcast(&s.cv);
		while (s.seen != s.go || !s.asleep)
			cv_wait(&s.cv, &s.lock);
	}
	s.done = true;
	cv_broadcast(&s.cv);
	elsewhere = s.elsewhere;
	mutex_exit(&s.lock);
	kthread_join(l);
	cv_destroy(&s.cv);
	mutex_destroy(&s.lock);
	CHECK(error == 0);
	CHECK(elsewhere == 0);
	return NULL;
}

struct mover {
	const char	*msg;
	bool		done;
};

static void
mover_thread(void *arg)
{
	struct mover *m = arg;
	const char *msg = NULL;
	int i;

	for (i = 0; i < 3 && msg == NULL; i++)
		msg = test_self();
	m->msg = msg;
	atomic_store_release(&m->done, true);
	kthread_exit(0);
}

struct changer {
	struct mover	*mover;
	lwp_t		*lwp;
};

static void
changer_thread(void *arg)
{
	struct changer *c = arg;
	pri_t pri = c->lwp->l_priority;
	u_int n;

	for (n = 0; !atomic_load_acquire(&c->mover->done); n++) {
		lwp_lock(c->lwp);
		lwp_changepri(c->lwp, pri + (n & 1));
		lwp_unlock(c->lwp);
		if (n % 1024 == 0)
			yield();
	}
	kthread_exit(0);
}

/*
 * A thread whose priority changes while it is on its way to another CPU
 * gets there all the same.
 *
 * Another thread makes the changes, one that holds no lock.  The caller
 * holds sysctl's: whoever waits for that lends the caller its priority,
 * and with a real-time one yield() would never let the mover run.
 */
static const char *
test_changepri(void)
{
	struct mover m = { .msg = NULL, .done = false };
	struct changer c = { .mover = &m };
	lwp_t *l;
	int error;

	error = kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_MUSTJOIN,
	    NULL, mover_thread, &m, &c.lwp, "afftest");
	CHECK(error == 0);
	error = kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_MUSTJOIN,
	    NULL, changer_thread, &c, &l, "affchange");
	if (error == 0)
		kthread_join(l);
	kthread_join(c.lwp);
	CHECK(error == 0);
	return m.msg;
}

struct starter {
	struct cpu_info	*first;
};

static void
starter_thread(void *arg)
{
	struct starter *st = arg;

	st->first = curcpu();
	kthread_exit(0);
}

/*
 * A thread that is restricted before it is made runnable starts on a
 * CPU of the set.
 */
static const char *
test_idle(void)
{
	struct starter st;
	struct cpu_info *target;
	kcpuset_t *set;
	lwp_t *l;
	int i, error, error2 = 0;

	target = last_usable();
	kcpuset_create(&set, true);
	kcpuset_set(set, cpu_index(target));
	for (i = 0; i < 20; i++) {
		st.first = NULL;
		error = kthread_create(PRI_NONE,
		    KTHREAD_MPSAFE | KTHREAD_MUSTJOIN | KTHREAD_IDLE, NULL,
		    starter_thread, &st, &l, "afftest");
		if (error)
			break;
		error2 = lwp_setaffinity(l, set);
		mutex_enter(proc0.p_lock);
		lwp_lock(l);
		setrunnable(l);
		mutex_exit(proc0.p_lock);
		kthread_join(l);
		if (error2 != 0 || st.first != target)
			break;
	}
	kcpuset_destroy(set);
	CHECK(error == 0);
	CHECK(error2 == 0);
	CHECK(st.first == target);
	return NULL;
}

/*
 * A thread that kthread_create() bound to one CPU keeps to it.
 */
static const char *
test_bound(void)
{
	struct sleeper s;
	kcpuset_t *set;
	lwp_t *l;
	int error;

	memset(&s, 0, sizeof(s));
	mutex_init(&s.lock, MUTEX_DEFAULT, IPL_NONE);
	cv_init(&s.cv, "afftest");
	s.target = curcpu();	/* any; not looked at */
	kcpuset_create(&set, true);
	kcpuset_set(set, cpu_index(last_usable()));

	error = kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_MUSTJOIN,
	    last_usable(), sleeper_thread, &s, &l, "afftest");
	CHECK(error == 0);
	error = lwp_setaffinity(l, set);
	kcpuset_destroy(set);
	mutex_enter(&s.lock);
	s.done = true;
	cv_broadcast(&s.cv);
	mutex_exit(&s.lock);
	kthread_join(l);
	cv_destroy(&s.cv);
	mutex_destroy(&s.lock);
	CHECK(error == EINVAL);
	return NULL;
}

/*
 * A thread restricted to one CPU, asleep there, that stays until it is
 * released: for what cpuctl(8) and psrset(8) make of it meanwhile.
 * kern.affinity_tester.cpu says which CPU.
 */
static struct sleeper held;
static lwp_t *held_lwp;
static int held_cpu = -1;

static const char *
test_hold(void)
{
	kcpuset_t *set;
	int error;

	CHECK(held_lwp == NULL);
	memset(&held, 0, sizeof(held));
	mutex_init(&held.lock, MUTEX_DEFAULT, IPL_NONE);
	cv_init(&held.cv, "afftest");
	held.target = last_usable();
	kcpuset_create(&set, true);
	kcpuset_set(set, cpu_index(held.target));
	error = kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_MUSTJOIN,
	    NULL, sleeper_thread, &held, &held_lwp, "affheld");
	if (error) {
		held_lwp = NULL;
		kcpuset_destroy(set);
		cv_destroy(&held.cv);
		mutex_destroy(&held.lock);
	}
	CHECK(error == 0);
	mutex_enter(&held.lock);
	while (!held.asleep)
		cv_wait(&held.cv, &held.lock);
	mutex_exit(&held.lock);
	error = lwp_setaffinity(held_lwp, set);
	kcpuset_destroy(set);
	/* Once round, so that it sleeps on its CPU. */
	mutex_enter(&held.lock);
	held.go++;
	cv_broadcast(&held.cv);
	while (held.seen != held.go || !held.asleep)
		cv_wait(&held.cv, &held.lock);
	mutex_exit(&held.lock);
	held_cpu = cpu_index(held.target);
	CHECK(error == 0);
	CHECK(held_lwp->l_cpu == held.target);
	return NULL;
}

static const char *
test_release(void)
{
	u_int elsewhere;
	bool online;

	CHECK(held_lwp != NULL);
	online = usable(held.target);
	mutex_enter(&held.lock);
	held.go++;
	cv_broadcast(&held.cv);
	while (held.seen != held.go || !held.asleep)
		cv_wait(&held.cv, &held.lock);
	held.done = true;
	cv_broadcast(&held.cv);
	elsewhere = held.elsewhere;
	mutex_exit(&held.lock);
	kthread_join(held_lwp);
	held_lwp = NULL;
	held_cpu = -1;
	cv_destroy(&held.cv);
	mutex_destroy(&held.lock);
	/* Its CPU is as it was, and it never ran on another. */
	CHECK(online);
	CHECK(elsewhere == 0);
	return NULL;
}

static const struct {
	const char *name;
	const char *(*fn)(void);
} tests[] = {
	{ "self",	test_self },
	{ "changepri",	test_changepri },
	{ "other",	test_other },
	{ "idle",	test_idle },
	{ "bound",	test_bound },
	{ "hold",	test_hold },
	{ "release",	test_release },
};

static int
affinity_tester_run(SYSCTLFN_ARGS)
{
	struct sysctlnode node;
	char tname[32];
	const char *msg;
	u_int i;
	int error;

	tname[0] = '\0';
	node = *rnode;
	node.sysctl_data = tname;
	node.sysctl_size = sizeof(tname);
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;

	if (!tester_begin())
		return ENXIO;
	msg = "no such test";
	mutex_enter(&run_lock);
	for (i = 0; i < __arraycount(tests); i++) {
		if (strcmp(tname, tests[i].name) == 0) {
			msg = (*tests[i].fn)();
			/* Leave the caller as it was found. */
			(void)lwp_setaffinity(curlwp, NULL);
			break;
		}
	}
	strlcpy(result, msg != NULL ? msg : "passed", sizeof(result));
	mutex_exit(&run_lock);
	tester_end();
	if (msg != NULL)
		printf("affinity_tester: %s: %s\n", tname, msg);
	return msg != NULL ? EIO : 0;
}

static int
affinity_tester_init(void)
{
	const struct sysctlnode *rnode;
	int error;

	mutex_init(&run_lock, MUTEX_DEFAULT, IPL_NONE);
	strlcpy(result, "not run", sizeof(result));

	error = sysctl_createv(&clog, 0, NULL, &rnode, CTLFLAG_PERMANENT,
	    CTLTYPE_NODE, "affinity_tester",
	    SYSCTL_DESCR("lwp_setaffinity(9) tests"),
	    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL);
	if (error)
		goto fail;
	error = sysctl_createv(&clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE, CTLTYPE_STRING, "run",
	    SYSCTL_DESCR("name of the test to run"),
	    affinity_tester_run, 0, NULL, 32, CTL_CREATE, CTL_EOL);
	if (error)
		goto fail;
	error = sysctl_createv(&clog, 0, &rnode, NULL, CTLFLAG_PERMANENT,
	    CTLTYPE_STRING, "result",
	    SYSCTL_DESCR("outcome of the last test"),
	    NULL, 0, result, sizeof(result), CTL_CREATE, CTL_EOL);
	if (error)
		goto fail;
	error = sysctl_createv(&clog, 0, &rnode, NULL, CTLFLAG_PERMANENT,
	    CTLTYPE_INT, "cpu",
	    SYSCTL_DESCR("CPU of the thread that is held, or -1"),
	    NULL, 0, &held_cpu, 0, CTL_CREATE, CTL_EOL);
	if (error)
		goto fail;
	return 0;

fail:
	sysctl_teardown(&clog);
	mutex_destroy(&run_lock);
	return error;
}

static int
affinity_tester_modcmd(modcmd_t cmd, void *arg)
{

	switch (cmd) {
	case MODULE_CMD_INIT:
		return affinity_tester_init();
	case MODULE_CMD_FINI:
		tester_close();
		if (held_lwp != NULL) {
			tester_reopen();
			return EBUSY;
		}
		sysctl_teardown(&clog);
		mutex_destroy(&run_lock);
		return 0;
	default:
		return ENOTTY;
	}
}
