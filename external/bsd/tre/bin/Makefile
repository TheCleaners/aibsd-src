#	$NetBSD: Makefile,v 1.2 2012/08/22 05:39:18 dholland Exp $

TREDIST=	${.CURDIR}/../dist

# agrep.c here is the NetBSD version (binary-file check, recursive
# search); upstream's src/agrep.c is not used.

CPPFLAGS+=	-I${TREDIST}/lib
CPPFLAGS+=	-DHAVE_CONFIG_H=1

BINDIR=		/usr/bin
PROG=		agrep
SRCS=		agrep.c
LDADD+=		-ltre
DPADD+=		${LIBTRE}

WARNS=	4

.include <bsd.prog.mk>
