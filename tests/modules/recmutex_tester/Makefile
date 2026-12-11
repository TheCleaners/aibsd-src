#	$NetBSD$

.include <bsd.own.mk>

.PATH:		${.CURDIR}/../../rump/kernspace

KMOD=		recmutex_tester
KMODULEDIR=	${TESTSBASE}/modules/${KMOD}

SRCS=		recmutex_tester.c recmutex.c
CPPFLAGS+=	-I${.CURDIR}/../../rump/kernspace

ATFFILE=	no
NOMAN=		# defined

.include <bsd.test.mk>
.include <bsd.kmodule.mk>
