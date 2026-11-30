#	$NetBSD: Makefile,v 1.2 2012/04/15 08:37:32 mrg Exp $
#

GNUHOSTDIST=	${.CURDIR}/../../external/lgpl3/mpfr/dist

CONFIGURE_ARGS+=	--with-gmp=${TOOLDIR:Q}

CONFIGURE_ARGS+=--disable-shared

# Host MPFR only serves the cross compiler, which does not use its
# binary128 conversion functions.  Autodetecting them breaks with
# clang on glibc hosts: configure falls back to `#define _Float128
# __float128', which then clashes with glibc's <bits/floatn.h> in
# every later configure test (seen with clang 23, glibc, Debian).
CONFIGURE_ARGS+=--disable-float128

.include "${.CURDIR}/../Makefile.gnuhost"

# Force avoiding possibly non-executable install-sh.
CONFIGURE_ENV+= ac_cv_path_mkdir="${TOOLDIR}/bin/${MACHINE_GNU_PLATFORM}-install -d"
