#	$NetBSD: Makefile.inc,v 1.11 2026/10/04 03:28:45 mrg Exp $
#	@(#)Makefile.inc	8.1 (Berkeley) 6/4/93

.PATH: ${.PARSEDIR}

SRCS+=	regbref.c regcomp.c regdfa.c regerror.c regexec.c regparse.c \
	regpath.c regprog.c regsub.c

# [=x=] reads the locale's collation
CPPFLAGS.regparse.c+=	-I${LIBCDIR}/locale

MAN+=	regex.3 re_format.7

MLINKS+=regex.3 regcomp.3 regex.3 regexec.3 regex.3 regerror.3 \
	regex.3 regfree.3 regex.3 regnsub.3 regex.3 regasub.3
