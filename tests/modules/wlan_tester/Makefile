#	$NetBSD$
#
# The 802.11 stack's kernel-side tests as a module, for a kernel that has
# the stack and wtap(4) (pseudo-device wtap).  The module is compiled
# with the stack's options as the rump kernel has them (every option);
# it refuses to run on a kernel whose stack was configured otherwise.

.include <bsd.own.mk>

S=		${NETBSDSRCDIR}/sys
NET80211TESTS=	${.CURDIR}/../../net/net80211

.PATH:		${NET80211TESTS}/kernspace ${NET80211TESTS}/kernspace_wtap

KMOD=		wlan_tester
KMODULEDIR=	${TESTSBASE}/modules/${KMOD}

SRCS=		wlan_tester.c wtap_tests.c kat_ccmp.c kat_tkip.c kat_wep.c

CPPFLAGS+=	-I${NET80211TESTS}/kernspace -I${NET80211TESTS}/kernspace_wtap
CPPFLAGS+=	-I${S}/net80211/dist/tests
CPPFLAGS+=	-I${S}/rump/net/lib/libwlan/opt -I${S}/net80211/compat
CPPFLAGS+=	-include ${S}/net80211/compat/ieee80211_compat.h
COPTS+=		-fwrapv
# FreeBSD's cipher tests compare int with size_t.
COPTS.kat_ccmp.c+=	-Wno-sign-compare
COPTS.kat_tkip.c+=	-Wno-sign-compare
COPTS.kat_wep.c+=	-Wno-sign-compare
CWARNFLAGS+=	-Wno-shadow -Wno-pointer-arith -Wno-write-strings
CWARNFLAGS+=	-Wno-type-limits

ATFFILE=	no
NOMAN=		# defined

.include <bsd.test.mk>
.include <bsd.kmodule.mk>
