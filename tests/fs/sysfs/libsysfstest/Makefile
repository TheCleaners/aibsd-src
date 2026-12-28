#	$NetBSD$
#
# sysfs and the kernel's side of its tests, as a private rump library.
# The file system is built here, not taken from a library of its own,
# for the switch that SYSFS_TEST adds.
#

.include <bsd.own.mk>

RUMPTOP=	${NETBSDSRCDIR}/sys/rump
.PATH:		${NETBSDSRCDIR}/sys/fs/sysfs

LIB=		sysfstest
LIBISPRIVATE=	yes

SRCS=		sysfs_subr.c sysfs_vfsops.c sysfs_vnops.c
SRCS+=		sysfs_test.c

CPPFLAGS+=	-DSYSFS_TEST

.include "${RUMPTOP}/Makefile.rump"
.include <bsd.lib.mk>
.include <bsd.klinks.mk>
