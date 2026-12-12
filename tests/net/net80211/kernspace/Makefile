# $NetBSD$
#
# FreeBSD's cipher known-answer tests (sys/net80211/dist/tests), built
# into the rump kernel as the stack's own files are.

.include <bsd.own.mk>

RUMPTOP=	${NETBSDSRCDIR}/sys/rump
S=		${NETBSDSRCDIR}/sys

LIB=		rumpnet_wlan_kat
LIBISPRIVATE=	yes
SRCS=		kat_ccmp.c kat_tkip.c kat_wep.c

CPPFLAGS+=	-I${S}/net80211/dist/tests -I${.CURDIR}
CPPFLAGS+=	-I${RUMPTOP}/net/lib/libwlan/opt -I${S}/net80211/compat
CPPFLAGS+=	-include ${S}/net80211/compat/ieee80211_compat.h
COPTS+=		-Wno-shadow -Wno-pointer-arith -Wno-write-strings
COPTS+=		-Wno-type-limits

.include "${RUMPTOP}/Makefile.rump"
.include <bsd.lib.mk>
.include <bsd.klinks.mk>
