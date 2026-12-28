# $NetBSD: Makefile,v 1.6 2021/12/13 23:59:35 maya Exp $

.include <bsd.own.mk>

# nouveau's firmware is in external/linux-firmware.

.if ${MKNVIDIAFIRMWARE} != "no"
SUBDIR+=	open
.endif
.if ${MKTEGRAFIRMWARE} != "no"
SUBDIR+=	tegra
.endif

.include <bsd.subdir.mk>
