#	$NetBSD$

.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/fs/sysfs

SUBDIR=		libsysfstest .WAIT

TESTS_C=	t_sysfs

LIBSYSFSTESTDIR!=	cd ${.CURDIR}/libsysfstest && ${PRINTOBJDIR}
CPPFLAGS+=	-I${.CURDIR}/libsysfstest
LDFLAGS+=	-L${LIBSYSFSTESTDIR}
LDADD+=		-Wl,--whole-archive -lsysfstest -Wl,--no-whole-archive
DPADD+=		${LIBSYSFSTESTDIR}/libsysfstest.a
LDADD+=		${LIBRUMPBASE}

.include <bsd.test.mk>
