# $NetBSD: Makefile,v 1.15 2022/07/17 14:11:40 riastradh Exp $

#
# At some point this needs to turn into linux.kmod and a proper home for it
# found.  For now pickup the linux_work.c from the (increasingly poorly
# named) common area.
#

.include "../Makefile.inc"

.PATH: ${S}/external/bsd/common/linux
.PATH: ${S}/external/bsd/drm2/linux

CPPFLAGS+=	-I${S}/external/bsd/common/include
CPPFLAGS+=	-I${S}/external/bsd/drm2/include

CPPFLAGS+=	-DKBUILD_MODNAME_ID=${KMOD}

KMOD=	drmkms_linux
MKLDSCRIPT=yes	# link sets: static initializers, init calls

# common/linux
SRCS+=	linux_rcu.c
SRCS+=	linux_srcu.c
SRCS+=	linux_tasklet.c
SRCS+=	linux_printk.c
SRCS+=	linux_work.c
SRCS+=	linux_slab.c

# drm2/linux
SRCS+=	linux_atomic64.c
SRCS+=	linux_backlight.c
SRCS+=	linux_device.c
SRCS+=	linux_devres.c
SRCS+=	linux_dma.c
SRCS+=	linux_dma_buf.c
SRCS+=	linux_dma_fence.c
SRCS+=	linux_dma_fence_array.c
SRCS+=	linux_dma_fence_chain.c
SRCS+=	linux_dma_fence_unwrap.c
SRCS+=	linux_hwmon.c
SRCS+=	linux_aperture.c
SRCS+=	linux_irq.c
SRCS+=	linux_mempool.c
.if ${MACHINE_ARCH} == "x86_64" || ${MACHINE_ARCH} == "i386"
SRCS+=	linux_x86.c
.endif
# The Linux ACPI glue, where GENERIC kernels have acpi(4) (as in
# <linux/acpi.h>).
.if ${MACHINE_ARCH} == "x86_64" || ${MACHINE_ARCH} == "i386" || \
    ${MACHINE_CPU} == "aarch64"
SRCS+=	linux_acpi.c
.endif
SRCS+=	linux_dma_resv.c
SRCS+=	linux_dmi.c
SRCS+=	linux_kfile.c
SRCS+=	linux_firmware.c
SRCS+=	linux_hrtimer.c
SRCS+=	linux_hdmi.c
SRCS+=	linux_i2c.c
SRCS+=	linux_idr.c
SRCS+=	linux_maple_tree.c
SRCS+=	linux_irq_work.c
SRCS+=	linux_kmap.c
SRCS+=	linux_page.c
SRCS+=	linux_gup.c
SRCS+=	linux_hmm.c
SRCS+=	linux_shmem.c
SRCS+=	linux_kthread.c
SRCS+=	linux_list_sort.c
SRCS+=	linux_mmap.c
SRCS+=	linux_mmu_notifier.c
SRCS+=	linux_module.c
SRCS+=	linux_notifier.c
SRCS+=	linux_pci.c
SRCS+=	linux_pci_driver.c
SRCS+=	linux_pci_sysfs.c
SRCS+=	linux_auxiliary.c
SRCS+=	linux_bus.c
SRCS+=	linux_sysctl_table.c
SRCS+=	linux_faux.c
SRCS+=	linux_platform.c
SRCS+=	linux_pm_runtime.c
SRCS+=	linux_rational.c
SRCS+=	linux_component.c
.if ${MACHINE} == "evbarm"
SRCS+=	linux_of.c
SRCS+=	linux_clk.c
SRCS+=	linux_gpio.c
.endif
SRCS+=	linux_radixtree.c
SRCS+=	linux_rbtree.c
SRCS+=	linux_rwsem.c
SRCS+=	linux_task.c
SRCS+=	linux_set_memory.c
SRCS+=	linux_shrinker.c
SRCS+=	linux_static_init.c
SRCS+=	linux_stop_machine.c
SRCS+=	linux_sync_file.c
SRCS+=	linux_sysfs.c
SRCS+=	linux_wait.c
SRCS+=	linux_wait_bit.c
SRCS+=	linux_writecomb.c
SRCS+=	linux_ww_mutex.c
SRCS+=	linux_xa.c

WARNS=	3

.include <bsd.kmodule.mk>
