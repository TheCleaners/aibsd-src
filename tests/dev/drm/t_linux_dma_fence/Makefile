NOMAN=
.include <bsd.own.mk>

PROG=		t_linux_dma_fence

.PATH:		${.CURDIR}/..

CPPFLAGS.t_linux_dma_fence.c+=	-D_RUMPKERNEL

BINDIR=		${TESTSBASE}/dev/drm

LIBLINUXDIR!=	cd ${.CURDIR}/../liblinux && ${PRINTOBJDIR}
LDFLAGS+=	-L${LIBLINUXDIR}
LDADD+=		-Wl,--whole-archive -lrumpdev_drm_linux -Wl,--no-whole-archive
DPADD+=		${LIBLINUXDIR}/librumpdev_drm_linux.a
DPADD+=		${ATF_C}

LDADD+=		-lrumpdev_sysmon -lrumpdev ${LIBRUMPBASE} -latf-c

.include <bsd.prog.mk>
