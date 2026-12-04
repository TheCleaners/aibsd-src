# $NetBSD: Makefile,v 1.1 2020/10/15 17:44:44 mgorny Exp $
#

.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/sys/x86
CPPFLAGS+=	-I${NETBSDSRCDIR}/sys

TESTS_C=	t_convert_xmm_s87
TESTS_C+=	t_hw_model

.include <bsd.test.mk>
