NOMAN=
.include <bsd.own.mk>

PROG=		t_linux_rbtree

.PATH:		${.CURDIR}/..

CPPFLAGS.t_linux_rbtree.c+=	-I${NETBSDSRCDIR}/sys/external/bsd/common/include
CPPFLAGS.t_linux_rbtree.c+=	-I${NETBSDSRCDIR}/sys/external/bsd/drm2/include
CPPFLAGS.t_linux_rbtree.c+=	-D_RUMPKERNEL

BINDIR=		${TESTSBASE}/dev/drm

LIBLINUXDIR!=	cd ${.CURDIR}/../liblinux && ${PRINTOBJDIR}
LDFLAGS+=	-L${LIBLINUXDIR}
LDADD+=		-Wl,--whole-archive -lrumpdev_drm_linux -Wl,--no-whole-archive
DPADD+=		${LIBLINUXDIR}/librumpdev_drm_linux.a
DPADD+=		${ATF_C}

LDADD+=		-lrumpdev_sysmon -lrumpdev ${LIBRUMPBASE} -latf-c

.include <bsd.prog.mk>
