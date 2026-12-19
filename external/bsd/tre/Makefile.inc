#	$NetBSD: Makefile.inc,v 1.4 2017/11/21 03:03:31 rin Exp $
#	@(#)Makefile.inc	8.1 (Berkeley) 6/4/93

# regex sources
TREDIST= ${NETBSDSRCDIR}/external/bsd/tre/dist

CPPFLAGS+=	-I${TREDIST}/lib -I${TREDIST}/include -I${.CURDIR}/../include
CPPFLAGS+=	-DHAVE_CONFIG_H=1
# libtre is TRE's own API (tre_regcomp and friends, TRE's regex_t):
# built against the system <regex.h> it would export regcomp(3) and
# friends and take them over from libc in every program linked with it.

WARNS=	5
# casts in upstream's regcomp.c
CWARNFLAGS+=	-Wno-cast-qual
