#	$NetBSD: Makefile,v 1.10 2018/08/12 09:03:21 christos Exp $
#	$OpenBSD: Makefile,v 1.6 2003/06/25 15:00:04 millert Exp $

PROG=	grep
SRCS=	file.c grep.c queue.c util.c

LINKS=	${BINDIR}/grep ${BINDIR}/egrep	\
	${BINDIR}/grep ${BINDIR}/fgrep

MLINKS=	grep.1 egrep.1	\
	grep.1 fgrep.1

COPTS.grep.c += -Wno-format-nonliteral
COPTS.util.c += -Wno-format-nonliteral

.include <bsd.prog.mk>
