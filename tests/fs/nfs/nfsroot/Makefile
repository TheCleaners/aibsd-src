#	$NetBSD$
#

.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/fs/nfs/nfsroot

TESTS_SH=	t_nfsroot_reattach
TESTS_SH+=	t_vnd

# Static, and it locks itself in memory: it runs while the root it
# would be loaded from is unreachable.
PROGS=		h_nfsroot_reattach
MAN.h_nfsroot_reattach=	# none
BINDIR=		${TESTSDIR}
LDSTATIC.h_nfsroot_reattach=	-static

.include <bsd.test.mk>
