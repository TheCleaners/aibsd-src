# $NetBSD: Makefile,v 1.1 2024/08/20 08:20:19 ozaki-r Exp $
#

.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/net/if_shmif

SHMIFD=		${NETBSDSRCDIR}/sys/rump/net/lib/libshmif
.PATH:		${SHMIFD}
CPPFLAGS+=	-I${SHMIFD}

TESTS_C+=	t_ring
SRCS.t_ring=	t_ring.c shmif_busops.c

.for name in shmif
TESTS_SH+=		t_${name}
TESTS_SH_SRC_t_${name}=	../net_common.sh t_${name}.sh
.endfor

.include <bsd.test.mk>
