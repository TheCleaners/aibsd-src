#	$NetBSD: Makefile,v 1.5 2020/03/01 18:08:13 christos Exp $
#

.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/dev/sysmon

# t_swsensor loads and unloads the swsensor module.
TEST_METADATA.t_swsensor+=	is_exclusive=true


SUBDIR=		libpower .WAIT

TESTS_C=	t_power_profile
TESTS_C+=	t_swwdog

CPPFLAGS+=	-D_KERNTYPES

# The library itself is not installed.
POWERLIBDIR!=	cd ${.CURDIR}/libpower && ${PRINTOBJDIR}
LDADD.t_power_profile+=	-Wl,--whole-archive \
		${POWERLIBDIR}/librumpdev_power_test.a -Wl,--no-whole-archive
DPADD.t_power_profile+=	${POWERLIBDIR}/librumpdev_power_test.a

LDADD+=	-lrumpdev_sysmon -lrumpdev ${LIBRUMPBASE}

WARNS=	4

TESTS_SH=	t_swsensor

.include <bsd.test.mk>
