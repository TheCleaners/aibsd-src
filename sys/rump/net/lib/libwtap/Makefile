#	$NetBSD$
#
# wtap(4), software 802.11 radios, as a rump kernel component.

S!=	cd ${.CURDIR}/../../../..; pwd

.PATH:	${S}/dev/wtap ${S}/dev/wtap/plugins ${S}/dev/wtap/wtap_hal

LIB=	rumpnet_wtap
COMMENT=wtap(4) software 802.11 radios

IOCONF=	WTAP.ioconf
SRCS=	if_wtap.c if_medium.c wtap_netbsd.c visibility.c hal.c
SRCS+=	wtap_component.c

# As files.wtap: the FreeBSD kernel interfaces of net80211/compat.
CPPFLAGS+=	-I${.CURDIR}/../libwlan/opt -I${S}/net80211/compat
CPPFLAGS+=	-include ${S}/net80211/compat/ieee80211_compat.h
# FreeBSD builds its kernel with -fwrapv; the code relies on it.
COPTS+=	-fwrapv
COPTS+=	-Wno-shadow -Wno-pointer-arith -Wno-write-strings -Wno-type-limits

.include <bsd.lib.mk>
.include <bsd.klinks.mk>
