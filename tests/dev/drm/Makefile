#
# Tests for the drm2 Linux compatibility layer, run in a rump kernel,
# and of DRM devices on a real kernel (t_vgem, t_vkms; skipped without them).
#

.include <bsd.own.mk>

SUBDIR=		liblinux .WAIT

TESTSDIR=	${TESTSBASE}/dev/drm

TESTS_SUBDIRS=	t_linux_rbtree
TESTS_SUBDIRS+=	t_linux_xarray
TESTS_SUBDIRS+=	t_linux_dma_fence
TESTS_SUBDIRS+=	t_linux_dma_resv
TESTS_SUBDIRS+=	t_linux_task
TESTS_SUBDIRS+=	t_linux_misc
TESTS_SUBDIRS+=	t_linux_device
TESTS_SUBDIRS+=	t_linux_file
TESTS_SUBDIRS+=	t_vgem
TESTS_SUBDIRS+=	t_vkms

.include <bsd.test.mk>
