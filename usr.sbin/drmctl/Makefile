#	$NetBSD$

PROG=	drmctl
SRCS=	drmctl.c drmobj.c edid.c pattern.c text.c color.c planes.c
MAN=	drmctl.8

# DRM's userspace API, from the imported Linux sources; compat/ stands
# in for the Linux uapi headers they include.
CPPFLAGS+=	-I${.CURDIR}/compat
CPPFLAGS+=	-I${NETBSDSRCDIR}/sys/external/bsd/drm2/dist/include/uapi/drm
CPPFLAGS+=	-D__user=
# The console font, for -i.
CPPFLAGS.text.c+=	-I${NETBSDSRCDIR}/sys

LDADD+=	-lm
DPADD+=	${LIBM}

.include <bsd.prog.mk>
