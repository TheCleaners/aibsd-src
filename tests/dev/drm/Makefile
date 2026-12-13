#
# Tests for the drm2 Linux compatibility layer, run in a rump kernel,
# of DRM devices on a real kernel (t_vgem, t_vkms; skipped without them),
# and of the GPU drivers as loadable modules (t_modules).
#

.include <bsd.own.mk>

SUBDIR=		liblinux .WAIT

TESTSDIR=	${TESTSBASE}/dev/drm

# Each test loads, unloads or depends on kernel modules: one at a time.
TEST_METADATA+=	is_exclusive=true


TESTS_PROG_SUBDIRS=	t_linux_rbtree
TESTS_PROG_SUBDIRS+=	t_linux_xarray
TESTS_PROG_SUBDIRS+=	t_linux_dma_fence
TESTS_PROG_SUBDIRS+=	t_linux_dma_resv
TESTS_PROG_SUBDIRS+=	t_linux_task
TESTS_PROG_SUBDIRS+=	t_linux_misc
TESTS_PROG_SUBDIRS+=	t_linux_device
TESTS_PROG_SUBDIRS+=	t_linux_file
TESTS_PROG_SUBDIRS+=	t_vgem
TESTS_PROG_SUBDIRS+=	t_vkms

TESTS_SH=	t_modules

.include <bsd.test.mk>
