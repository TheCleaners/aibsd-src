.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/usr.sbin/dtrace

# Each test loads, unloads or depends on kernel modules: one at a time.
TEST_METADATA+=	is_exclusive=true

TESTS_SH=	t_dtrace

.include <bsd.test.mk>
