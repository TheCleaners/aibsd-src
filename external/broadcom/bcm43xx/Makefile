# $NetBSD: Makefile,v 1.5 2019/07/24 06:53:42 wiz Exp $

NOMAN=	# define

FILES=	LICENCE.broadcom_bcm43xx LICENCE.cypress
FILES+=	BCM43430A1.hcd
FILES+=	BCM43430B0.hcd
FILES+=	BCM4343A2.hcd
FILES+=	BCM4345C0.hcd
FILES+=	BCM4345C5.hcd

FILESDIR=	/usr${FIRMWAREDIR}/bcm43xx

# Patch files by board, named <chip>.<hw.model>.hcd as in Raspberry Pi's
# bluez-firmware: some boards come with either of two chips.
SYMLINKS+=	BCM43430A1.hcd ${FILESDIR}/BCM43430A1.raspberrypi,3-model-b.hcd
SYMLINKS+=	BCM43430A1.hcd ${FILESDIR}/BCM43430A1.raspberrypi,model-zero-w.hcd
SYMLINKS+=	BCM43430B0.hcd ${FILESDIR}/BCM43430B0.raspberrypi,model-zero-2-w.hcd
SYMLINKS+=	BCM43430B0.hcd ${FILESDIR}/BCM43430B0.raspberrypi,model-zero-3-w.hcd
SYMLINKS+=	BCM4343A2.hcd ${FILESDIR}/BCM4343A2.raspberrypi,0-compute-module.hcd
SYMLINKS+=	BCM4345C0.hcd ${FILESDIR}/BCM4345C0.raspberrypi,3-model-a-plus.hcd
SYMLINKS+=	BCM4345C0.hcd ${FILESDIR}/BCM4345C0.raspberrypi,3-model-b-plus.hcd
SYMLINKS+=	BCM4345C0.hcd ${FILESDIR}/BCM4345C0.raspberrypi,4-compute-module.hcd
SYMLINKS+=	BCM4345C0.hcd ${FILESDIR}/BCM4345C0.raspberrypi,4-model-a.hcd
SYMLINKS+=	BCM4345C0.hcd ${FILESDIR}/BCM4345C0.raspberrypi,4-model-b.hcd
SYMLINKS+=	BCM4345C0.hcd ${FILESDIR}/BCM4345C0.raspberrypi,5-compute-module.hcd
SYMLINKS+=	BCM4345C0.hcd ${FILESDIR}/BCM4345C0.raspberrypi,5-model-b.hcd
SYMLINKS+=	BCM4345C0.hcd ${FILESDIR}/BCM4345C0.raspberrypi,500.hcd
SYMLINKS+=	BCM4345C5.hcd ${FILESDIR}/BCM4345C5.raspberrypi,4-compute-module.hcd
SYMLINKS+=	BCM4345C5.hcd ${FILESDIR}/BCM4345C5.raspberrypi,400.hcd

.include <bsd.links.mk>
.include <bsd.files.mk>
