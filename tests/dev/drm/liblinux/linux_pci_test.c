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
 * The Linux PCI driver bridge (linux_pci.c): device id matching as
 * Linux's pci_match_one_device, registration, and system sleep through
 * a driver's dev_pm_ops in Linux's order.  Attaching to real devices
 * needs PCI hardware; the first ported driver exercises that.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/systm.h>

#include <linux/pci.h>
#include <linux/pm.h>
#include <linux/static_init_netbsd.h>

#include "drm_linux_tests.h"

#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" ___STRING(__LINE__) ": " #cond;   \
	} while (0)

static const struct pci_device_id ids[] = {
	{ PCI_DEVICE(0x1002, 0x7550), .driver_data = 1 },
	{ .vendor = 0x1002, .device = 0x1234, .subvendor = 0x1458,
	  .subdevice = PCI_ANY_ID, .driver_data = 2 },
	{ PCI_DEVICE(0x1002, PCI_ANY_ID), .class = 0x030000,
	  .class_mask = 0xffffff, .driver_data = 3 },	/* any AMD VGA */
	{ 0 }
};

static char pm_log[32];
static unsigned pm_n;
static int pm_fail_at;		/* 1-based step that fails, 0 none */

static int
step(char c)
{

	if (pm_n < sizeof(pm_log) - 1)
		pm_log[pm_n++] = c;
	pm_log[pm_n] = '\0';
	return (int)pm_n == pm_fail_at ? -EIO : 0;
}

static int p_prepare(struct device *d) { return step('p'); }
static void p_complete(struct device *d) { (void)step('c'); }
static int p_suspend(struct device *d) { return step('s'); }
static int p_suspend_late(struct device *d) { return step('l'); }
static int p_suspend_noirq(struct device *d) { return step('n'); }
static int p_resume_noirq(struct device *d) { return step('N'); }
static int p_resume_early(struct device *d) { return step('E'); }
static int p_resume(struct device *d) { return step('R'); }

static const struct dev_pm_ops pmops = {
	.prepare = p_prepare,
	.complete = p_complete,
	.suspend = p_suspend,
	.suspend_late = p_suspend_late,
	.suspend_noirq = p_suspend_noirq,
	.resume_noirq = p_resume_noirq,
	.resume_early = p_resume_early,
	.resume = p_resume,
};

static struct pci_driver tdrv = {
	.name = "pcitest",
	.id_table = ids,
	.driver.pm = &pmops,
};

static struct pci_driver tdrv2 = {
	.name = "pcitest2",
	.id_table = ids,
};

const char *
drm_linux_test_pci_bridge(void)
{
	const struct pci_device_id *id;
	struct pci_dev pdev;

	drm_linux_test_setup();
	LINUX_STATIC_INIT_RUN();	/* after misc_static's FINI, if any */

	/* Matching.  */
	id = linux_pci_match_ids(ids, 0x1002, 0x7550, 0x1043, 0x0001,
	    0x038000);
	CHECK(id != NULL && id->driver_data == 1);	/* subsys: any */
	id = linux_pci_match_ids(ids, 0x1002, 0x1234, 0x1458, 0x7777,
	    0x038000);
	CHECK(id != NULL && id->driver_data == 2);
	id = linux_pci_match_ids(ids, 0x1002, 0x1234, 0x1043, 0x7777,
	    0x038000);
	CHECK(id == NULL);		/* wrong subvendor, not VGA */
	id = linux_pci_match_ids(ids, 0x1002, 0x9999, 0, 0, 0x030000);
	CHECK(id != NULL && id->driver_data == 3);	/* by class */
	id = linux_pci_match_ids(ids, 0x1002, 0x9999, 0, 0, 0x030001);
	CHECK(id == NULL);		/* prog-if differs under the mask */
	id = linux_pci_match_ids(ids, 0x10de, 0x7550, 0, 0, 0x030000);
	CHECK(id == NULL);		/* other vendor */

	memset(&pdev, 0, sizeof(pdev));
	pdev.vendor = 0x1002;
	pdev.device = 0x9999;
	pdev.class = 0x030000;
	CHECK(pci_match_id(ids, &pdev) == &ids[2]);
	CHECK(pci_match_id(NULL, &pdev) == NULL);

	/* Registration fills in the driver core's name.  */
	CHECK(pci_register_driver(&tdrv) == 0);
	CHECK(tdrv.driver.name != NULL &&
	    strcmp(tdrv.driver.name, "pcitest") == 0);
	CHECK(to_pci_driver(&tdrv.driver) == &tdrv);

	/* No driver bound, or no pm ops: nothing to do.  */
	CHECK(linux_pci_pm_suspend(&pdev));
	pdev.driver = &tdrv;

	/* Suspend and resume in Linux's order.  */
	pm_n = 0; pm_fail_at = 0;
	CHECK(linux_pci_pm_suspend(&pdev));
	CHECK(strcmp(pm_log, "psln") == 0);
	pm_n = 0;
	CHECK(linux_pci_pm_resume(&pdev));
	CHECK(strcmp(pm_log, "NERc") == 0);

	/* A failed suspend step is unwound, back to complete.  */
	pm_n = 0; pm_fail_at = 3;		/* suspend_late fails */
	CHECK(!linux_pci_pm_suspend(&pdev));
	CHECK(strcmp(pm_log, "pslRc") == 0);
	pm_n = 0; pm_fail_at = 1;		/* prepare fails */
	CHECK(!linux_pci_pm_suspend(&pdev));
	CHECK(strcmp(pm_log, "p") == 0);

	/* A failed resume step is reported; the rest still runs.  */
	pm_n = 0; pm_fail_at = 2;
	CHECK(!linux_pci_pm_resume(&pdev));
	CHECK(strcmp(pm_log, "NERc") == 0);

	/*
	 * A failed probe counts for that driver at that place, and only
	 * until the driver goes.
	 */
	linux_pci_failed_record(&tdrv, 1, 2, 3);
	linux_pci_failed_record(&tdrv2, 1, 2, 3);
	CHECK(linux_pci_failed_p(&tdrv, 1, 2, 3));
	CHECK(!linux_pci_failed_p(&tdrv, 1, 2, 0));
	CHECK(!linux_pci_failed_p(&tdrv, 0, 2, 3));
	pci_unregister_driver(&tdrv);
	CHECK(!linux_pci_failed_p(&tdrv, 1, 2, 3));
	CHECK(linux_pci_failed_p(&tdrv2, 1, 2, 3));
	CHECK(pci_register_driver(&tdrv2) == 0);
	pci_unregister_driver(&tdrv2);
	CHECK(!linux_pci_failed_p(&tdrv2, 1, 2, 3));
	return NULL;
}
