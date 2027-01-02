/*	$NetBSD: linux_module.c,v 1.14 2022/09/01 01:54:38 riastradh Exp $	*/

/*-
 * Copyright (c) 2014 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Taylor R. Campbell.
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

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: linux_module.c,v 1.14 2022/09/01 01:54:38 riastradh Exp $");

#include <sys/module.h>
#ifndef _MODULE
#include <sys/once.h>
#endif

#include <linux/acpi.h>
#include <linux/auxiliary_bus.h>
#include <linux/backlight.h>
#include <linux/interrupt.h>
#include <asm/processor.h>
#include <linux/atomic.h>
#include <linux/dma-fence.h>
#include <linux/highmem.h>
#include <linux/mm.h>
#include <linux/mmu_notifier.h>
#include <linux/vmalloc.h>
#include <linux/hwmon.h>
#include <linux/idr.h>
#include <linux/io.h>
#include <linux/irq_work.h>
#include <linux/kthread.h>
#include <linux/fs.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/static_init_netbsd.h>
#include <linux/sysfs.h>
#include <linux/mutex.h>
#include <linux/rcupdate.h>
#include <linux/tasklet.h>
#include <linux/wait.h>
#include <linux/wait_bit.h>
#include <linux/workqueue.h>
#include <linux/xarray.h>

MODULE(MODULE_CLASS_MISC, drmkms_linux,
    "i2cexec,sysfs,sysfs_pci,sysmon_envsys");

static int
linux_init(void)
{
	int error;

	/*
	 * Statically defined objects first: any code may use them.
	 * Their XArrays allocate no nodes before they are used.
	 */
	linux_xa_init();
	linux_bus_init();
	linux_sysfs_init();
	linux_hwmon_init();
	LINUX_STATIC_INIT_RUN();

#if defined(__i386__) || defined(__x86_64__)
	linux_x86_init();
#endif
	linux_irq_init();

	error = linux_idr_module_init();
	if (error) {
		printf("linux: unable to initialize idr: %d\n", error);
		goto fail0;
	}

	error = linux_kmap_init();
	if (error) {
		printf("linux: unable to initialize kmap: %d\n", error);
		goto fail1;
	}

	error = linux_rcu_gc_init();
	if (error) {
		printf("linux: unable to initialize rcu gc: %d\n", error);
		goto fail2;
	}

	error = linux_workqueue_init();
	if (error) {
		printf("linux: unable to initialize workqueues: %d\n", error);
		goto fail3;
	}

	error = linux_writecomb_init();
	if (error) {
		printf("linux: unable to initialize write-combining: %d\n",
		    error);
		goto fail4;
	}

	error = linux_atomic64_init();
	if (error) {
		printf("linux: unable to initialize atomic64: %d\n", error);
		goto fail5;
	}

	error = linux_tasklets_init();
	if (error) {
		printf("linux: unable to initialize tasklets: %d\n", error);
		goto fail6;
	}

	error = linux_wait_bit_init();
	if (error) {
		printf("linux: unable to initialize wait_bit: %d\n", error);
		goto fail7;
	}

	error = linux_sched_init();
	if (error) {
		printf("linux: unable to initialize tasks: %d\n", error);
		goto fail8;
	}

	error = linux_kthread_init();
	if (error) {
		printf("linux: unable to initialize kthread: %d\n", error);
		goto fail9;
	}

	linux_irq_work_init();
	linux_dma_fences_init();
	linux_file_init();
	linux_page_init();
	linux_gup_init();
	linux_mmap_init();
	linux_mmu_notifier_init();
	linux_hmm_init();
	linux_backlight_init();
	linux_wait_init();
	linux_auxiliary_init();
#ifdef LINUX_ACPI
	linux_acpi_init();
#endif
	aprint_debug("linux: initialized\n");

	return 0;

fail10: __unused
	linux_kthread_fini();
fail9:	linux_sched_fini();
fail8:	linux_wait_bit_fini();
fail7:	linux_tasklets_fini();
fail6:	linux_atomic64_fini();
fail5:	linux_writecomb_fini();
fail4:	linux_workqueue_fini();
fail3:	linux_rcu_gc_fini();
fail2:	linux_kmap_fini();
fail1:	linux_idr_module_fini();
fail0:	LINUX_STATIC_FINI_RUN();
	linux_hwmon_fini();
	linux_sysfs_fini();
	linux_xa_fini();
	linux_bus_fini();
	return error;
}

int	linux_guarantee_initialized(void); /* XXX */
int
linux_guarantee_initialized(void)
{
#ifdef _MODULE
	return 0;
#else
	static ONCE_DECL(linux_init_once);

	return RUN_ONCE(&linux_init_once, &linux_init);
#endif
}

static void
linux_fini(void)
{

#ifdef LINUX_ACPI
	linux_acpi_fini();
#endif
	linux_auxiliary_fini();
	linux_wait_fini();
	linux_backlight_fini();
	linux_irq_fini();
	linux_hmm_fini();
	linux_mmu_notifier_fini();
	linux_mmap_fini();
	linux_gup_fini();
	linux_page_fini();
	linux_file_fini();
	linux_dma_fences_fini();
	linux_irq_work_fini();
	linux_kthread_fini();
	linux_sched_fini();
	linux_wait_bit_fini();
	linux_tasklets_fini();
	linux_atomic64_fini();
	linux_writecomb_fini();
	linux_workqueue_fini();
	linux_rcu_gc_fini();
	linux_kmalloc_fini();
	linux_kmap_fini();
	linux_idr_module_fini();
	LINUX_STATIC_FINI_RUN();
	linux_hwmon_fini();
	linux_sysfs_fini();
	linux_xa_fini();
	linux_bus_fini();
}

static int
drmkms_linux_modcmd(modcmd_t cmd, void *arg __unused)
{

	switch (cmd) {
	case MODULE_CMD_INIT:
#ifdef _MODULE
		return linux_init();
#else
		return linux_guarantee_initialized();
#endif
	case MODULE_CMD_FINI:
		linux_fini();
		return 0;
	default:
		return ENOTTY;
	}
}
