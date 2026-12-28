#
# The parts of the drm2 Linux compatibility layer under test, built as a
# private rump library.  Add sources here as they get tests.
#

.include <bsd.own.mk>

RUMPTOP=	${NETBSDSRCDIR}/sys/rump
# <Makefile.rump> leaves _RUMPKERNEL out on native-ABI archs (x86), and
# the sources test it (linux_slab.c, linux_task.c, <linux/slab.h>).
CPPFLAGS+=	-D_RUMPKERNEL
.PATH:		${NETBSDSRCDIR}/sys/external/bsd/drm2/linux
.PATH:		${NETBSDSRCDIR}/sys/external/bsd/common/linux
.PATH:		${NETBSDSRCDIR}/sys/external/bsd/drm2/drm
.PATH:		${NETBSDSRCDIR}/sys/fs/sysfs

LIB=		rumpdev_drm_linux
LIBISPRIVATE=	yes

SRCS=		linux_rbtree.c
SRCS+=		linux_static_init.c
SRCS+=		linux_xa.c
SRCS+=		linux_dma_fence.c
SRCS+=		linux_rcu.c
SRCS+=		linux_slab.c
SRCS+=		linux_printk.c
SRCS+=		linux_work.c
SRCS+=		linux_irq_work.c
SRCS+=		linux_ww_mutex.c
SRCS+=		linux_dma_fence_array.c
SRCS+=		linux_dma_fence_chain.c
SRCS+=		linux_dma_fence_unwrap.c
SRCS+=		linux_dma_resv.c
SRCS+=		linux_bus.c
SRCS+=		linux_device.c
SRCS+=		linux_platform.c
SRCS+=		linux_pm_runtime.c
SRCS+=		linux_component.c
SRCS+=		linux_devres.c
SRCS+=		linux_kfile.c
SRCS+=		linux_mmap_stub.c
SRCS+=		linux_dma_stub.c
SRCS+=		linux_mmu_notifier.c
SRCS+=		linux_aperture_stub.c
SRCS+=		linux_dma_buf.c
SRCS+=		linux_sync_file.c
SRCS+=		linux_sysfs.c
SRCS+=		sysfs_subr.c
SRCS+=		linux_wait.c
SRCS+=		linux_wait_bit.c
SRCS+=		linux_kthread.c
SRCS+=		linux_task.c
SRCS+=		linux_rwsem.c
SRCS+=		linux_idr.c
SRCS+=		linux_maple_tree.c
SRCS+=		linux_hrtimer.c
SRCS+=		linux_radixtree.c
SRCS+=		linux_tasklet.c
SRCS+=		linux_pci_driver.c
SRCS+=		linux_shrinker.c
SRCS+=		linux_backlight.c
SRCS+=		linux_hwmon.c
SRCS+=		drm_sysctl.c

# Kernel-side test code (see drm_linux_tests.h).
SRCS+=		linux_xarray_test.c
SRCS+=		linux_dma_fence_test.c
SRCS+=		linux_dma_resv_test.c
SRCS+=		linux_sched_test.c
SRCS+=		linux_mmu_notifier_test.c
SRCS+=		linux_misc_test.c
SRCS+=		linux_pci_test.c
SRCS+=		linux_platform_test.c
SRCS+=		linux_component_test.c
SRCS+=		linux_shrinker_test.c
SRCS+=		linux_initcall_test.c
SRCS+=		linux_initcall_fail_test.c
SRCS+=		linux_device_test.c
SRCS+=		linux_sysfs_test.c
SRCS+=		linux_file_test.c
SRCS+=		linux_dma_buf_test.c
SRCS+=		linux_backlight_test.c
SRCS+=		linux_hwmon_test.c
SRCS+=		linux_node_test.c
SRCS+=		linux_work_test.c
SRCS+=		linux_srcu.c

# Same include order as files.drmkms_linux.
CPPFLAGS+=	-I${NETBSDSRCDIR}/sys/external/bsd/common/include
CPPFLAGS+=	-I${NETBSDSRCDIR}/sys/external/bsd/drm2/include
CPPFLAGS+=	-DKBUILD_MODNAME_ID=drm_linux_test
CPPFLAGS+=	-DSYSFS_TEST	# a removal that does not wait, on demand
# As the kernel build: compiler attributes and Linux's integer model.
CPPFLAGS+=	-include ${NETBSDSRCDIR}/sys/external/bsd/common/include/linux/compiler_types.h

.include "${RUMPTOP}/Makefile.rump"
.include <bsd.lib.mk>
.include <bsd.klinks.mk>
