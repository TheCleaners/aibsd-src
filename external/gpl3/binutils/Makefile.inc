# $NetBSD: Makefile.inc,v 1.2 2016/10/26 18:00:46 christos Exp $
.include <bsd.own.mk>

# The dialect that upstream builds with: the default of GCC 16.
CSTD=	gnu23

TOP:=	${.PARSEDIR}
DIST:=	${TOP}/dist
