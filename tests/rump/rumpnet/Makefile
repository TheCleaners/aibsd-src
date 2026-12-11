# $NetBSD: Makefile,v 1.1 2011/03/10 14:09:46 pooka Exp $

.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/rump/rumpnet

TESTS_C=	t_mbuf_jumbo

PROGDPLIBS+=	kernspace	${.CURDIR}/../kernspace
LDADD+=		-lrumpnet_netinet -lrumpnet_net -lrumpnet ${LIBRUMPBASE}

WARNS=	4

TESTS_SH=	t_shmif

.include <bsd.test.mk>
