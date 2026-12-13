#	$NetBSD: Makefile,v 1.2 2016/08/03 23:53:50 pgoyette Exp $
#

.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/dev/fss

TESTS_SH=	t_fss
TEST_METADATA.t_fss+=	is_exclusive=true	# vnd0 and fss0, in both cases

.include <bsd.test.mk>
