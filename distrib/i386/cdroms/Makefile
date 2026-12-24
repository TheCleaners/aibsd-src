#	$NetBSD: Makefile,v 1.6 2026/01/09 19:46:57 nia Exp $

SUBDIR=
SUBDIR+=	bootcd
SUBDIR+=	bootcd-com
SUBDIR+=	installdvd

.include <bsd.own.mk>

# 700 MB are too few for the sets with LLVM.
.if !defined(CDSOURCE) && ${MKLLVM} == "no"
SUBDIR+=	installcd
.endif

TARGETS+=       release iso_image

.include <bsd.subdir.mk>
