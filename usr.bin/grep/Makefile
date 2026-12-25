#	$NetBSD: Makefile,v 1.10 2018/08/12 09:03:21 christos Exp $
#	$OpenBSD: Makefile,v 1.6 2003/06/25 15:00:04 millert Exp $

PROG=	grep
SRCS=	file.c grep.c pattern.c util.c

MAN=	grep.1 zgrep.1

LINKS=	${BINDIR}/grep ${BINDIR}/egrep	\
	${BINDIR}/grep ${BINDIR}/fgrep	\
	${BINDIR}/grep ${BINDIR}/zgrep	\
	${BINDIR}/grep ${BINDIR}/zegrep	\
	${BINDIR}/grep ${BINDIR}/zfgrep

MLINKS=	grep.1 egrep.1		\
	grep.1 fgrep.1		\
	zgrep.1 zegrep.1	\
	zgrep.1 zfgrep.1

.include <bsd.prog.mk>
