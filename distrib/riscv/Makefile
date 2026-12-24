#	$NetBSD: Makefile,v 1.1 2015/03/28 12:54:31 matt Exp $

.include <bsd.own.mk>

SUBDIR=		ramdisk
.if ${MACHINE_ARCH} == "riscv64"
SUBDIR+=	liveimage
.endif
#SUBDIR+=	 .WAIT md-kernel
TARGETS+=	release

live_image: .MAKE
	${MAKEDIRTARGET} liveimage live_image

.include <bsd.subdir.mk>
