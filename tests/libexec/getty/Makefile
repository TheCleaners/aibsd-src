#	$NetBSD$

NOMAN=		# defined

.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/libexec/getty

TESTS_C=	t_getty

LDADD.t_getty+=	-lutil
DPADD.t_getty+=	${LIBUTIL}

.include <bsd.test.mk>
