#	$NetBSD: Makefile,v 1.36 2023/10/07 12:15:53 rin Exp $

.include <bsd.own.mk>

USE_SHLIBDIR=	yes

# The functions are in libc (lib/libc/crypt); this library keeps only
# the int-returning setkey and encrypt for binaries built before POSIX
# made them void.
LIB=	crypt
SRCS=	libcrypt_compat.c

.include <bsd.lib.mk>
