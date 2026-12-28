#	$NetBSD$

.include <bsd.own.mk>

PROG=	mount_sysfs
SRCS=	mount_sysfs.c pathadj.c
MAN=	mount_sysfs.8

MOUNT=	${NETBSDSRCDIR}/sbin/mount
CPPFLAGS+= -I${NETBSDSRCDIR}/sys -I${MOUNT}
.PATH:	${MOUNT}

DPADD+=	${LIBUTIL}
LDADD+=	-lutil

.include <bsd.prog.mk>
