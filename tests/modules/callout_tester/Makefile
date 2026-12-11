#	$NetBSD$

.include <bsd.own.mk>

KMOD=		callout_tester
KMODULEDIR=	${TESTSBASE}/modules/${KMOD}

.PATH:		${.CURDIR}/../../rump/kernspace

SRCS=		callout_tester.c callout_lock.c
CPPFLAGS+=	-I${.CURDIR}/../../rump/kernspace

ATFFILE=	no
NOMAN=		# defined

.include <bsd.test.mk>
.include <bsd.kmodule.mk>
