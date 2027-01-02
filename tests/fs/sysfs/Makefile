#	$NetBSD$

.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/fs/sysfs

SUBDIR=		libsysfstest .WAIT

TESTS_C=	t_sysfs
# On the kernel that runs, against its PCI devices.
TESTS_C+=	t_pcisysfs

LIBSYSFSTESTDIR!=	cd ${.CURDIR}/libsysfstest && ${PRINTOBJDIR}
CPPFLAGS.t_sysfs.c+=	-I${.CURDIR}/libsysfstest
LDFLAGS.t_sysfs+=	-L${LIBSYSFSTESTDIR}
LDADD.t_sysfs+=		-Wl,--whole-archive -lsysfstest -Wl,--no-whole-archive
DPADD.t_sysfs+=		${LIBSYSFSTESTDIR}/libsysfstest.a
LDADD.t_sysfs+=		${LIBRUMPBASE}

.include <bsd.test.mk>
