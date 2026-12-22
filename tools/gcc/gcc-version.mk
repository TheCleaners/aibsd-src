#	$NetBSD: gcc-version.mk,v 1.34 2026/09/26 23:33:53 mrg Exp $

# common location for tools and native build

.if ${HAVE_GCC} == 16
NETBSD_GCC_VERSION=nb1 20261221
.endif
