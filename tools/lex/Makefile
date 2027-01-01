#	$NetBSD: Makefile,v 1.12 2018/08/23 06:21:37 christos Exp $

HOSTPROGNAME=	${_TOOL_PREFIX}lex
HOST_SRCDIR=	external/bsd/flex/bin

.include "${.CURDIR}/../Makefile.host"
HOST_CPPFLAGS+=	-DM4=\"${TOOL_M4}\"
# The host build leaves flex's config.h out, and nbtool_config.h does not
# look for these.
HOST_CPPFLAGS+=	-DHAVE_NETINET_IN_H -DHAVE_STDBOOL_H

.y.c .l.c .y.h:
	@true


__BUILD: .USE
	(echo '#include "nbtool_config.h"'; \
	echo "#include <init${.TARGET}>") > ${.TARGET}

scan.c: __BUILD
parse.c: __BUILD
parse.h: __BUILD

scan.c: parse.h
parse.h: Makefile

CLEANFILES+=scan.c parse.c parse.h
