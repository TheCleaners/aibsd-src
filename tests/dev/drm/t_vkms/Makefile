NOMAN=
.include <bsd.own.mk>

# A device test, not a rump one: it needs a kernel with vkms (the vkms
# module or `pseudo-device vkms') and skips without one.

PROG=		t_vkms

.PATH:		${.CURDIR}/..

CPPFLAGS+=	-D__user=	# the uapi headers mark user pointers
CPPFLAGS+=	-I${.CURDIR}/../uapi
CPPFLAGS+=	-I${NETBSDSRCDIR}/sys/external/bsd/drm2/dist/include/uapi/drm

BINDIR=		${TESTSBASE}/dev/drm

DPADD+=		${ATF_C}
LDADD+=		-latf-c

.include <bsd.prog.mk>
