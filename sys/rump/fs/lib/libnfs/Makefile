#	$NetBSD: Makefile,v 1.13 2015/10/19 16:16:36 pooka Exp $
#

.PATH:  ${.CURDIR}/../../../../nfs

LIB=	rumpfs_nfs
COMMENT=NFS client

SRCS=	krpc_subr.c nfs_bio.c nfs_boot.c nfs_bootroot.c nfs_kq.c nfs_node.c		\
	nfs_socket.c nfs_clntsocket.c nfs_clntsubs.c nfs_subs.c		\
	nfs_iod.c nfs_vfsops.c nfs_vnops.c nfs_bootdhcp.c nfs_bootparam.c

CPPFLAGS+=	-DNFS_BOOT_DHCP -DNFS_BOOT_BOOTPARAM

# These files boot a machine from the network, which a rump kernel doesn't
# do: without their part for IPv6 the library needs no nfs_boot6.c, and
# nothing that this needs of the IPv6 stack.
.for f in krpc_subr.c nfs_boot.c nfs_bootroot.c
CPPFLAGS.${f}+=	-imacros ${.CURDIR}/noinet6.h
.endfor

.include <bsd.lib.mk>
.include <bsd.klinks.mk>
