#	$NetBSD$
#
# The kernel's side of t_power_profile, as a private rump library: the
# clock domains, which a rump kernel has no use for by itself, and stand-ins
# for the drivers.
#

.include <bsd.own.mk>

RUMPTOP=	${NETBSDSRCDIR}/sys/rump
CPPFLAGS+=	-D_RUMPKERNEL
.PATH:		${NETBSDSRCDIR}/sys/kern

LIB=		rumpdev_power_test
LIBISPRIVATE=	yes

SRCS=		kern_cpufreq.c
SRCS+=		power_test.c

.include "${RUMPTOP}/Makefile.rump"
.include <bsd.lib.mk>
.include <bsd.klinks.mk>
