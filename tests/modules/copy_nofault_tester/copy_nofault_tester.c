/*	$NetBSD$	*/

/*
 * Carries out copies from and to the address space of the process that
 * asks, for tests/modules/t_copy_nofault.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kmem.h>
#include <sys/lwp.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/sysctl.h>

#if defined(__x86_64__) || defined(__i386__)
#include <machine/cpu.h>
#define	CNT_HAVE_SWITCHED
#endif

#include "copy_nofault_tester.h"

MODULE(MODULE_CLASS_MISC, copy_nofault_tester, NULL);

#ifdef CNT_HAVE_SWITCHED
static int switched = 1;
#else
static int switched = 0;
#endif

static struct sysctllog *clog;
static kmutex_t run_lock;
static kmutex_t spin_lock;
static struct cnt_op last;
static uint8_t *kbuf;
#ifdef __HAVE_COPY_NOFAULT
static int supported = 1;
#else
static int supported = 0;
#endif

static int
cnt_copy(const struct cnt_op *op)
{
	void *uaddr = (void *)(uintptr_t)op->co_addr;
	const size_t len = (size_t)op->co_len;

#ifdef CNT_HAVE_SWITCHED
	/*
	 * An LWP that was switched in finds its address space not loaded
	 * yet: the first copy loads it, and that may block.  Put the CPU
	 * into that state for the one copy, with the spin mutex held, and
	 * back: the address space is loaded all the while.
	 */
	if ((op->co_op & CNT_SWITCHED) != 0) {
		const int owant = curcpu()->ci_want_pmapload;
		int error;

		KASSERT(kpreempt_disabled());
		curcpu()->ci_want_pmapload = 1;
		if ((op->co_op & ~(CNT_SPIN | CNT_SWITCHED)) == CNT_IN_NOFAULT)
			error = copyin_nofault(uaddr, kbuf, len);
		else
			error = copyout_nofault(kbuf, uaddr, len);
		curcpu()->ci_want_pmapload = owant;
		return error;
	}
#endif

	switch (op->co_op & ~(CNT_SPIN | CNT_SWITCHED)) {
	case CNT_IN:
		return copyin(uaddr, kbuf, len);
	case CNT_OUT:
		return copyout(kbuf, uaddr, len);
	case CNT_IN_NOFAULT:
		return copyin_nofault(uaddr, kbuf, len);
	case CNT_OUT_NOFAULT:
		return copyout_nofault(kbuf, uaddr, len);
	default:
		return ENOTTY;
	}
}

static int
copy_nofault_tester_op(SYSCTLFN_ARGS)
{
	struct sysctlnode node;
	struct cnt_op op;
	size_t i;
	int error;

	mutex_enter(&run_lock);
	op = last;
	mutex_exit(&run_lock);

	node = *rnode;
	node.sysctl_data = &op;
	node.sysctl_size = sizeof(op);
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;

	if (op.co_len > CNT_MAXLEN)
		return EINVAL;
	switch (op.co_op) {
	case CNT_IN:
	case CNT_OUT:
	case CNT_IN_NOFAULT:
	case CNT_OUT_NOFAULT:
	case CNT_IN_NOFAULT | CNT_SPIN:
	case CNT_OUT_NOFAULT | CNT_SPIN:
		break;
#ifdef CNT_HAVE_SWITCHED
	case CNT_IN_NOFAULT | CNT_SPIN | CNT_SWITCHED:
	case CNT_OUT_NOFAULT | CNT_SPIN | CNT_SWITCHED:
		break;
#endif
	default:
		/* The copies that may sleep are not made with a spin mutex. */
		return EINVAL;
	}

	mutex_enter(&run_lock);
	memset(kbuf, (int)op.co_fill, CNT_MAXLEN);
	if ((op.co_op & CNT_SPIN) != 0) {
		mutex_spin_enter(&spin_lock);
		op.co_error = cnt_copy(&op);
		mutex_spin_exit(&spin_lock);
	} else {
		op.co_error = cnt_copy(&op);
	}
	op.co_sum = 0;
	for (i = 0; i < (size_t)op.co_len; i++)
		op.co_sum += kbuf[i];
	op.co_flagged = (curlwp->l_pflag & LP_NOFAULT) != 0;
	op.co_done = last.co_done + 1;
	last = op;
	mutex_exit(&run_lock);
	return 0;
}

static int
copy_nofault_tester_init(void)
{
	const struct sysctlnode *rnode;
	int error;

	mutex_init(&run_lock, MUTEX_DEFAULT, IPL_NONE);
	mutex_init(&spin_lock, MUTEX_DEFAULT, IPL_VM);
	kbuf = kmem_zalloc(CNT_MAXLEN, KM_SLEEP);
	memset(&last, 0, sizeof(last));

	error = sysctl_createv(&clog, 0, NULL, &rnode, CTLFLAG_PERMANENT,
	    CTLTYPE_NODE, "copy_nofault_tester",
	    SYSCTL_DESCR("copyin_nofault(9) tests"),
	    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL);
	if (error)
		goto fail;
	error = sysctl_createv(&clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE, CTLTYPE_STRUCT, "op",
	    SYSCTL_DESCR("a copy to carry out, and the outcome of the last"),
	    copy_nofault_tester_op, 0, NULL, sizeof(struct cnt_op),
	    CTL_CREATE, CTL_EOL);
	if (error)
		goto fail;
	error = sysctl_createv(&clog, 0, &rnode, NULL, CTLFLAG_PERMANENT,
	    CTLTYPE_INT, "switched",
	    SYSCTL_DESCR("the state after a switch can be set up"),
	    NULL, 0, &switched, 0, CTL_CREATE, CTL_EOL);
	if (error)
		goto fail;
	error = sysctl_createv(&clog, 0, &rnode, NULL, CTLFLAG_PERMANENT,
	    CTLTYPE_INT, "supported",
	    SYSCTL_DESCR("the port has copies that do not fault"),
	    NULL, 0, &supported, 0, CTL_CREATE, CTL_EOL);
	if (error)
		goto fail;
	return 0;

fail:
	sysctl_teardown(&clog);
	kmem_free(kbuf, CNT_MAXLEN);
	mutex_destroy(&spin_lock);
	mutex_destroy(&run_lock);
	return error;
}

static int
copy_nofault_tester_modcmd(modcmd_t cmd, void *arg)
{

	switch (cmd) {
	case MODULE_CMD_INIT:
		return copy_nofault_tester_init();
	case MODULE_CMD_FINI:
		sysctl_teardown(&clog);
		kmem_free(kbuf, CNT_MAXLEN);
		mutex_destroy(&spin_lock);
		mutex_destroy(&run_lock);
		return 0;
	default:
		return ENOTTY;
	}
}
