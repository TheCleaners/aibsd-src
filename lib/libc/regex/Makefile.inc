#	$NetBSD: Makefile.inc,v 1.11 2026/10/04 03:28:45 mrg Exp $
#	@(#)Makefile.inc	8.1 (Berkeley) 6/4/93

# regex: TRE (external/bsd/tre) under the <regex.h> interface of
# regtre.c.  TRE's own names get a private prefix (tre/tre-names.h)
# and stay out of the dynamic symbol table.
TREDIST=	${NETBSDSRCDIR}/external/bsd/tre/dist
REGEXDIR:=	${.PARSEDIR}
TRELOCAL=	${NETBSDSRCDIR}/external/bsd/tre/lib

# The local copies (fixes not yet upstream) come before the dist.
.PATH: ${.PARSEDIR} ${TRELOCAL} ${TREDIST}/lib

TRESRCS=	regcomp.c regexec.c tre-ast.c tre-compile.c \
		tre-match-backtrack.c tre-match-parallel.c tre-mem.c \
		tre-parse.c tre-stack.c
SRCS+=	regtre.c regerror.c regsub.c ${TRESRCS}

.for s in ${TRESRCS}
CPPFLAGS.${s}+=	-DHAVE_CONFIG_H -I${REGEXDIR}/tre -I${TREDIST}/include \
		-I${TREDIST}/lib
COPTS.${s}+=	-fvisibility=hidden -Wno-cast-qual -Wno-missing-prototypes
.endfor
# [=x=] reads the locale's collation
CPPFLAGS.tre-parse.c+=	-I${LIBCDIR}/locale

MAN+=	regex.3 re_format.7

MLINKS+=regex.3 regcomp.3 regex.3 regexec.3 regex.3 regerror.3 \
	regex.3 regfree.3 regex.3 regnsub.3 regex.3 regasub.3
