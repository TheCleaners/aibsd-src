#	$NetBSD$

.include <bsd.own.mk>

.PATH:		${.CURDIR}/../../rump/kernspace

KMOD=		mbuf_jumbo_tester
KMODULEDIR=	${TESTSBASE}/modules/${KMOD}

SRCS=		mbuf_jumbo_tester.c mbuf_jumbo.c
CPPFLAGS+=	-I${.CURDIR}/../../rump/kernspace

ATFFILE=	no
NOMAN=		# defined

.include <bsd.test.mk>
.include <bsd.kmodule.mk>
