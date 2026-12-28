#	$NetBSD$

.include <bsd.own.mk>

PROG=		amd-smi
MAN=		amd-smi.1
BINDIR=		${X11BINDIR}
NOLINT=		yes

CPPFLAGS+=	-I${.CURDIR}/../../dist/include -I${DESTDIR}${X11INCDIR}

PROGDPLIBS+=	amd_smi	${.CURDIR}/../../lib/libamd_smi

.include <bsd.x11.mk>
.include <bsd.prog.mk>
