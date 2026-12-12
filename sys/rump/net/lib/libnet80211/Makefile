#	$NetBSD: Makefile,v 1.4 2015/10/19 16:16:38 pooka Exp $
#

.PATH:	${.CURDIR}/../../../../net80211/legacy

LIB=	rumpnet_net80211
COMMENT=IEEE 802.11 (wireless LAN) support

SRCS=	legacy_ieee80211.c legacy_ieee80211_amrr.c			\
	legacy_ieee80211_crypto.c legacy_ieee80211_crypto_ccmp.c	\
	legacy_ieee80211_crypto_none.c legacy_ieee80211_crypto_tkip.c	\
	legacy_ieee80211_crypto_wep.c legacy_ieee80211_input.c		\
	legacy_ieee80211_ioctl.c legacy_ieee80211_netbsd.c		\
	legacy_ieee80211_node.c legacy_ieee80211_output.c		\
	legacy_ieee80211_proto.c legacy_ieee80211_rssadapt.c		\
	legacy_ieee80211_xauth.c

.include <bsd.lib.mk>
.include <bsd.klinks.mk>
