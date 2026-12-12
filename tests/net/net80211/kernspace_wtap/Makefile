# $NetBSD$
#
# Tests of the 802.11 stack on wtap(4) radios, built into the rump
# kernel as the stack's own files are.

.include <bsd.own.mk>

RUMPTOP=	${NETBSDSRCDIR}/sys/rump
S=		${NETBSDSRCDIR}/sys

LIB=		rumpnet_wlan_wtaptest
LIBISPRIVATE=	yes
SRCS=		wtap_tests.c

CPPFLAGS+=	-I${.CURDIR}
CPPFLAGS+=	-I${RUMPTOP}/net/lib/libwlan/opt -I${S}/net80211/compat
CPPFLAGS+=	-include ${S}/net80211/compat/ieee80211_compat.h
COPTS+=		-Wno-shadow -Wno-pointer-arith -Wno-write-strings

.include "${RUMPTOP}/Makefile.rump"
.include <bsd.lib.mk>
.include <bsd.klinks.mk>
