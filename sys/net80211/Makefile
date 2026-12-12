#	$NetBSD: Makefile,v 1.5 2005/12/11 12:24:54 christos Exp $

# The headers of the legacy 802.11 stack, under their usual names until
# userland moves to the current stack, and under legacy/ (which they
# include each other from).  The headers in this directory under the
# same names belong to the current stack (see gen-headers.py) and are
# not installed yet.
SUBDIR=	legacy

INCSDIR= /usr/include/net80211

LEGACY_INCS=	_ieee80211.h ieee80211.h \
		ieee80211_crypto.h ieee80211_ioctl.h ieee80211_netbsd.h \
		ieee80211_node.h ieee80211_proto.h ieee80211_radiotap.h \
		ieee80211_rssadapt.h ieee80211_sysctl.h ieee80211_var.h

.include <bsd.kinc.mk>

# bsd.kinc.mk installs INCS under their own names; these come from
# legacy/ under the plain names.
.for h in ${LEGACY_INCS}
.if ${MKUPDATE} == "no"
${DESTDIR}${INCSDIR}/${h}!	${.CURDIR}/legacy/${h} __incinstall
.else
${DESTDIR}${INCSDIR}/${h}:	${.CURDIR}/legacy/${h} __incinstall
.endif
incinstall::	${DESTDIR}${INCSDIR}/${h}
.PRECIOUS:	${DESTDIR}${INCSDIR}/${h}
.endfor
