#	$NetBSD$

LIVEIMGBASE=	NetBSD-${DISTRIBVER}-${MACHINE_ARCH}-live	# gives ${IMGBASE}.img

EMUIMAGEMB?=	1907            	# 2GB USB flash memories aren't 2GiB
LIVEIMAGEMB=	${EMUIMAGEMB}
SWAPMB=		0			# No swap
IMAGEHOSTNAME=	netbsd

FILESDIR!=	cd ${.CURDIR}/../../../utils/embedded/files ; pwd

SPEC_EXTRA=	${.CURDIR}/spec.riscv64image
RC_CONF_EXTRA=	${.CURDIR}/rc.conf.riscv64image
IMGFILE_EXTRA=	${FILESDIR}/resize_gpt		etc/rc.d/resize_gpt

.include "${.CURDIR}/../Makefile.liveimage"
