#	$NetBSD$
#

.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/dev/vnd

TESTS_C=	t_vnd

LDADD+=	-lrumpdev_vnd -lrumpdev_disk -lrumpdev ${LIBRUMPBASE}
LDADD+=	-lutil

WARNS=	5

.include <bsd.test.mk>
