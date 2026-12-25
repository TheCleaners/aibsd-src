/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Tests of a PCI MSI with several messages.
 *
 * A device makes its messages by putting their number into the low bits
 * of the data it was given.  Hardly any device sends more than its first
 * message before its own driver has set it up, so this driver does what
 * the device would do: it reads the address and the data that the kernel
 * has written into the device, puts the number of the message into the
 * data, and has the local APIC send that vector to that CPU.
 *
 * It attaches to an idle xHCI controller whose MSI has several messages
 * and that no other driver has, and touches nothing of it but the MSI.
 * Writing a test's name to kern.msi_tester.run runs it; the write fails
 * when the test does and kern.msi_tester.result says why.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/cpu.h>
#include <sys/device.h>
#include <sys/interrupt.h>
#include <sys/kcpuset.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/sysctl.h>
#include <sys/systm.h>

#include <dev/pci/pcidevs.h>
#include <dev/pci/pcireg.h>
#include <dev/pci/pcivar.h>

#include <dev/usb/xhcireg.h>

#include <machine/cpuvar.h>
#include <machine/i82489reg.h>

#include "../h_tester_run.h"

#define	MSI_MAX		8

struct msi_tester_softc {
	device_t		sc_dev;
	struct pci_attach_args	sc_pa;
	int			sc_off;		/* of the capability */
};

static struct msi_tester_softc *tester_sc;

static pci_intr_handle_t *pihs;
static void *ihs[MSI_MAX];
static volatile u_int hits[MSI_MAX];
static int nmsgs;

static kmutex_t run_lock;
static char result[160];
static struct sysctllog *clog;

#define	FAIL(...) do {							      \
	snprintf(result, sizeof(result), __VA_ARGS__);			      \
	return EIO;							      \
} while (/*CONSTCOND*/0)

static int
msi_tester_intr(void *arg)
{

	atomic_inc_uint((volatile u_int *)arg);
	return 1;
}

static void
settle(void)
{

	kpause("msitest", false, MAX(1, mstohz(20)), NULL);
}

static bool
wait_hit(int n)
{

	for (int i = 0; i < 50 && hits[n] == 0; i++)
		settle();
	return hits[n] != 0;
}

static void
clear_hits(void)
{

	for (int i = 0; i < MSI_MAX; i++)
		hits[i] = 0;
}

static void
read_msi(pcireg_t *ctl, uint32_t *addr, uint32_t *data)
{
	const struct pci_attach_args * const pa = &tester_sc->sc_pa;
	const int off = tester_sc->sc_off;

	*ctl = pci_conf_read(pa->pa_pc, pa->pa_tag, off + PCI_MSI_CTL);
	if (*ctl & PCI_MSI_CTL_64BIT_ADDR) {
		*addr = pci_conf_read(pa->pa_pc, pa->pa_tag,
		    off + PCI_MSI_MADDR64_LO);
		*data = pci_conf_read(pa->pa_pc, pa->pa_tag,
		    off + PCI_MSI_MDATA64);
	} else {
		*addr = pci_conf_read(pa->pa_pc, pa->pa_tag,
		    off + PCI_MSI_MADDR);
		*data = pci_conf_read(pa->pa_pc, pa->pa_tag,
		    off + PCI_MSI_MDATA);
	}
}

/* What the device does to send message n. */
static void
send_msg(int n)
{
	uint32_t addr, data;
	pcireg_t ctl;

	read_msi(&ctl, &addr, &data);
	(void)(*x86_ipi)((data & 0xff) | n, __SHIFTOUT(addr, __BITS(19, 12)),
	    LAPIC_DLMODE_FIXED);
}

static int
establish(int n)
{
	const struct pci_attach_args * const pa = &tester_sc->sc_pa;

	pci_intr_setattr(pa->pa_pc, &pihs[n], PCI_INTR_MPSAFE, true);
	ihs[n] = pci_intr_establish_xname(pa->pa_pc, pihs[n], IPL_VM,
	    msi_tester_intr, __UNVOLATILE(&hits[n]),
	    device_xname(tester_sc->sc_dev));
	if (ihs[n] == NULL)
		FAIL("message %d of %d: cannot establish", n, nmsgs);
	return 0;
}

static int
setup(void)
{
	const struct pci_attach_args * const pa = &tester_sc->sc_pa;
	int error;

	nmsgs = MIN(MSI_MAX, pci_msi_count(pa->pa_pc, pa->pa_tag));
	error = pci_msi_alloc_exact(pa, &pihs, nmsgs);
	if (error) {
		pihs = NULL;
		FAIL("cannot allocate %d messages: %d", nmsgs, error);
	}
	clear_hits();
	return 0;
}

static int
teardown(void)
{
	const struct pci_attach_args * const pa = &tester_sc->sc_pa;
	uint32_t addr, data;
	pcireg_t ctl;

	for (int i = 0; i < MSI_MAX; i++) {
		if (ihs[i] != NULL)
			pci_intr_disestablish(pa->pa_pc, ihs[i]);
		ihs[i] = NULL;
	}
	if (pihs == NULL)
		return 0;
	pci_intr_release(pa->pa_pc, pihs, nmsgs);
	pihs = NULL;

	read_msi(&ctl, &addr, &data);
	if (ctl & PCI_MSI_CTL_MSI_ENABLE)
		FAIL("the MSI is still on after its release");
	return 0;
}

/* Each message runs its own handler, once, and no other one. */
static int
check_messages(const char *when)
{
	uint32_t addr, data;
	pcireg_t ctl;

	read_msi(&ctl, &addr, &data);
	if ((ctl & PCI_MSI_CTL_MSI_ENABLE) == 0)
		FAIL("%s: the MSI is off", when);
	if ((1 << __SHIFTOUT(ctl, PCI_MSI_CTL_MME_MASK)) != nmsgs)
		FAIL("%s: not %d messages: control %#x", when, nmsgs, ctl);
	if ((data & (nmsgs - 1)) != 0)
		FAIL("%s: vector %#x is no multiple of %d", when,
		    data & 0xff, nmsgs);

	for (int n = 0; n < nmsgs; n++) {
		if (ihs[n] == NULL)
			continue;
		clear_hits();
		send_msg(n);
		if (!wait_hit(n))
			FAIL("%s: message %d of %d did not run its handler",
			    when, n, nmsgs);
		settle();
		for (int i = 0; i < nmsgs; i++) {
			if (hits[i] != (i == n ? 1U : 0U))
				FAIL("%s: message %d of %d ran handler %d "
				    "%u times", when, n, nmsgs, i, hits[i]);
		}
	}
	return 0;
}

/* Which CPU the messages go to. */
static uint32_t
msg_cpu(void)
{
	uint32_t addr, data;
	pcireg_t ctl;

	read_msi(&ctl, &addr, &data);
	return __SHIFTOUT(addr, __BITS(19, 12));
}

static int
move_to(int n, struct cpu_info *ci)
{
	kcpuset_t *set;
	int error;

	kcpuset_create(&set, true);
	kcpuset_set(set, cpu_index(ci));
	error = interrupt_distribute(ihs[n], set, NULL);
	kcpuset_destroy(set);
	return error;
}

/* Move the messages to another CPU that takes interrupts. */
static int
move_away(void)
{
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;
	const uint32_t old = msg_cpu();

	for (CPU_INFO_FOREACH(cii, ci)) {
		if (ci->ci_cpuid != old && move_to(0, ci) == 0) {
			if (msg_cpu() != ci->ci_cpuid)
				FAIL("moved to CPU %u, but sent to %u",
				    (u_int)ci->ci_cpuid, msg_cpu());
			settle();
			return 0;
		}
	}
	FAIL("no CPU to move to");
}

/* Every message reaches its handler; and again after a release. */
static int
test_vectors(void)
{
	int error;

	for (int round = 0; round < 3; round++) {
		if ((error = setup()) != 0)
			return error;
		for (int n = 0; n < nmsgs; n++) {
			if ((error = establish(n)) != 0)
				return error;
		}
		if ((error = check_messages("at first")) != 0)
			return error;
		if ((error = teardown()) != 0)
			return error;
	}
	return 0;
}

/* The messages move together, with the first one and with no other. */
static int
test_move(void)
{
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;
	uint32_t old;
	int error, moves = 0;

	if ((error = setup()) != 0)
		return error;
	for (int n = 0; n < nmsgs; n++) {
		if ((error = establish(n)) != 0)
			return error;
	}

	for (int round = 0; round < 3; round++) {
		for (CPU_INFO_FOREACH(cii, ci)) {
			old = msg_cpu();
			if (ci->ci_cpuid == old)
				continue;
			error = move_to(1, ci);
			if (error == 0 || msg_cpu() != old)
				FAIL("message 1 moved away from message 0");

			/* Some CPUs take no interrupts. */
			if (move_to(0, ci) != 0)
				continue;
			if (msg_cpu() != ci->ci_cpuid)
				FAIL("moved to CPU %u, but sent to %u",
				    (u_int)ci->ci_cpuid, msg_cpu());
			/* A move may run the handlers once more. */
			settle();
			if ((error = check_messages("after a move")) != 0)
				return error;
			moves++;
		}
	}
	if (moves == 0)
		FAIL("no CPU to move to");
	return 0;
}

/*
 * What comes while a message has no handler, or is masked, waits for the
 * handler, also across a move.
 */
static int
test_hold(void)
{
	int error, last;

	if ((error = setup()) != 0)
		return error;
	last = nmsgs - 1;
	for (int n = 0; n < last; n++) {
		if ((error = establish(n)) != 0)
			return error;
	}

	for (int round = 0; round < 2; round++) {
		clear_hits();
		send_msg(last);
		settle();
		for (int i = 0; i < nmsgs; i++) {
			if (hits[i] != 0)
				FAIL("message %d has no handler, but %d ran",
				    last, i);
		}
		if (round == 1 && (error = move_away()) != 0)
			return error;
		if ((error = establish(last)) != 0)
			return error;
		if (!wait_hit(last))
			FAIL("message %d came before its handler and is lost%s",
			    last, round == 1 ? " in a move" : "");
		pci_intr_disestablish(tester_sc->sc_pa.pa_pc, ihs[last]);
		ihs[last] = NULL;
	}
	if ((error = establish(last)) != 0)
		return error;

	for (int round = 0; round < 2; round++) {
		settle();
		intr_mask(ihs[1]);
		clear_hits();
		send_msg(1);
		settle();
		if (round == 1 && (error = move_away()) != 0) {
			intr_unmask(ihs[1]);
			return error;
		}
		const u_int early = hits[1];
		intr_unmask(ihs[1]);
		if (early != 0)
			FAIL("message 1 is masked, but its handler ran");
		if (!wait_hit(1))
			FAIL("message 1 was masked and is lost%s",
			    round == 1 ? " in a move" : "");
	}
	settle();
	return check_messages("in the end");
}

static int
msi_tester_run(SYSCTLFN_ARGS)
{
	static const struct {
		const char	*name;
		int		(*func)(void);
	} tests[] = {
		{ "vectors",	test_vectors },
		{ "move",	test_move },
		{ "hold",	test_hold },
	};
	struct sysctlnode node;
	char tname[32];
	int error;
	u_int i;

	tname[0] = '\0';
	node = *rnode;
	node.sysctl_data = tname;
	node.sysctl_size = sizeof(tname);
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	for (i = 0; i < __arraycount(tests); i++) {
		if (strcmp(tname, tests[i].name) == 0)
			break;
	}
	if (i == __arraycount(tests))
		return EINVAL;

	if (!tester_begin())
		return ENXIO;
	mutex_enter(&run_lock);
	if (tester_sc == NULL) {
		strlcpy(result, "no device", sizeof(result));
		error = ENXIO;
	} else {
		strlcpy(result, "passed", sizeof(result));
		error = (*tests[i].func)();
		if (error) {
			char why[sizeof(result)];

			/* Keep the first reason. */
			strlcpy(why, result, sizeof(why));
			(void)teardown();
			strlcpy(result, why, sizeof(result));
		} else {
			error = teardown();
		}
	}
	mutex_exit(&run_lock);
	tester_end();
	return error;
}

static int
msi_tester_match(device_t parent, cfdata_t match, void *aux)
{
	const struct pci_attach_args * const pa = aux;

	if (tester_sc == NULL &&
	    PCI_CLASS(pa->pa_class) == PCI_CLASS_SERIALBUS &&
	    PCI_SUBCLASS(pa->pa_class) == PCI_SUBCLASS_SERIALBUS_USB &&
	    PCI_INTERFACE(pa->pa_class) == PCI_INTERFACE_XHCI &&
	    (pa->pa_flags & PCI_FLAGS_MSI_OKAY) != 0 &&
	    pci_msi_count(pa->pa_pc, pa->pa_tag) > 1)
		return 10;	/* before xhci(4) */
	return 0;
}

static void
msi_tester_attach(device_t parent, device_t self, void *aux)
{
	struct msi_tester_softc * const sc = device_private(self);
	const struct pci_attach_args * const pa = aux;

	sc->sc_dev = self;
	sc->sc_pa = *pa;
	if (!pci_get_capability(pa->pa_pc, pa->pa_tag, PCI_CAP_MSI,
	    &sc->sc_off, NULL)) {
		aprint_error(": no MSI\n");
		return;
	}
	aprint_naive("\n");
	aprint_normal(": MSI tests, %d messages\n",
	    pci_msi_count(pa->pa_pc, pa->pa_tag));
	tester_sc = sc;
}

static int
msi_tester_detach(device_t self, int flags)
{
	struct msi_tester_softc * const sc = device_private(self);

	mutex_enter(&run_lock);
	if (tester_sc == sc)
		tester_sc = NULL;
	mutex_exit(&run_lock);
	return 0;
}

CFDRIVER_DECL(msi_tester, DV_DULL, NULL);
CFATTACH_DECL_NEW(msi_tester, sizeof(struct msi_tester_softc),
    msi_tester_match, msi_tester_attach, msi_tester_detach, NULL);

static int msi_tester_loc[] = { -1, -1 };
static const struct cfparent msi_tester_parent = {
	"pci", "pci", DVUNIT_ANY
};
static struct cfdata msi_tester_cfdata[] = {
	{
		.cf_name = "msi_tester",
		.cf_atname = "msi_tester",
		.cf_unit = 0,
		.cf_fstate = FSTATE_STAR,
		.cf_loc = msi_tester_loc,
		.cf_flags = 0,
		.cf_pspec = &msi_tester_parent,
	},
	{ .cf_name = NULL }
};

static void
msi_tester_fini(void)
{

	sysctl_teardown(&clog);
	config_cfattach_detach("msi_tester", &msi_tester_ca);
	config_cfdriver_detach(&msi_tester_cd);
	mutex_destroy(&run_lock);
}

static int
msi_tester_init(void)
{
	const struct sysctlnode *rnode;
	int error;

	mutex_init(&run_lock, MUTEX_DEFAULT, IPL_NONE);
	strlcpy(result, "not run", sizeof(result));

	error = config_cfdriver_attach(&msi_tester_cd);
	if (error) {
		mutex_destroy(&run_lock);
		return error;
	}
	error = config_cfattach_attach("msi_tester", &msi_tester_ca);
	if (error) {
		config_cfdriver_detach(&msi_tester_cd);
		mutex_destroy(&run_lock);
		return error;
	}

	error = sysctl_createv(&clog, 0, NULL, &rnode, CTLFLAG_PERMANENT,
	    CTLTYPE_NODE, "msi_tester",
	    SYSCTL_DESCR("tests of an MSI with several messages"),
	    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL);
	if (error)
		goto fail;
	error = sysctl_createv(&clog, 0, &rnode, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE, CTLTYPE_STRING, "run",
	    SYSCTL_DESCR("name of the test to run"),
	    msi_tester_run, 0, NULL, 32, CTL_CREATE, CTL_EOL);
	if (error)
		goto fail;
	error = sysctl_createv(&clog, 0, &rnode, NULL, CTLFLAG_PERMANENT,
	    CTLTYPE_STRING, "result",
	    SYSCTL_DESCR("outcome of the last test"),
	    NULL, 0, result, sizeof(result), CTL_CREATE, CTL_EOL);
	if (error)
		goto fail;

	error = config_cfdata_attach(msi_tester_cfdata, 1);
	if (error)
		goto fail;
	return 0;

fail:
	msi_tester_fini();
	return error;
}

MODULE(MODULE_CLASS_DRIVER, msi_tester, "pci");

static int
msi_tester_modcmd(modcmd_t cmd, void *arg)
{
	int error;

	switch (cmd) {
	case MODULE_CMD_INIT:
		return msi_tester_init();
	case MODULE_CMD_FINI:
		tester_close();
		error = config_cfdata_detach(msi_tester_cfdata);
		if (error) {
			tester_reopen();
			return error;
		}
		msi_tester_fini();
		return 0;
	default:
		return ENOTTY;
	}
}
