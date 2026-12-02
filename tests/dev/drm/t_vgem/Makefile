NOMAN=
.include <bsd.own.mk>

# A device test, not a rump one: it needs a kernel with vgem (the vgem
# module or `pseudo-device vgem') and skips without one.

PROG=		t_vgem

.PATH:		${.CURDIR}/..

CPPFLAGS+=	-D__user=	# the uapi headers mark user pointers
CPPFLAGS+=	-I${.CURDIR}/../uapi
CPPFLAGS+=	-I${NETBSDSRCDIR}/sys/external/bsd/drm2/dist/include/uapi/drm
CPPFLAGS+=	-I${NETBSDSRCDIR}/sys/external/bsd/drm2/include/uapi

BINDIR=		${TESTSBASE}/dev/drm

DPADD+=		${ATF_C}
LDADD+=		-latf-c

.include <bsd.prog.mk>
