#	$NetBSD$

.include <bsd.own.mk>

.PATH:		${.CURDIR}/../../rump/kernspace

KMOD=		taskqueue_tester
KMODULEDIR=	${TESTSBASE}/modules/${KMOD}

SRCS=		taskqueue_tester.c taskqueue.c
CPPFLAGS+=	-I${.CURDIR}/../../rump/kernspace

ATFFILE=	no
NOMAN=		# defined

.include <bsd.test.mk>
.include <bsd.kmodule.mk>
