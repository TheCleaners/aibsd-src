#	$NetBSD$

.include <bsd.own.mk>

KMOD=		linkset_tester
KMODULEDIR=	${TESTSBASE}/modules/${KMOD}

# No MKLDSCRIPT: the loader has to define the bounds of the module's sets.
SRCS=		linkset_tester.c linkset_tester2.c

ATFFILE=	no
NOMAN=		# defined

.include <bsd.test.mk>
.include <bsd.kmodule.mk>
