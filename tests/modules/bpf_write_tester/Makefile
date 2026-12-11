#	$NetBSD$

.include <bsd.own.mk>

KMOD=		bpf_write_tester
KMODULEDIR=	${TESTSBASE}/modules/${KMOD}

.PATH:		${.CURDIR}/../../rump/kernspace

SRCS=		bpf_write_tester.c bpf_write.c
CPPFLAGS+=	-I${.CURDIR}/../../rump/kernspace

ATFFILE=	no
NOMAN=		# defined

.include <bsd.test.mk>
.include <bsd.kmodule.mk>
