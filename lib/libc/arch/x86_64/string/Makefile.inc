#	$NetBSD: Makefile.inc,v 1.7 2020/01/27 22:08:08 ad Exp $

# objects built from assembler sources
SRCS+=	ffs.S swab.S
NO_SRCS+= bzero.c memcpy.c		# in memset_simd.c, memmove_simd.c

# The SSE2 versions from FreeBSD (simd/, unmodified; amd64_archlevel.h there
# explains).  The integer ones in common/lib/libc/arch/x86_64/string and
# strncmp.S here are for the kernel and the dynamic loader, which must not
# touch the vector registers.
SIMD_STRING=	bcmp memccpy memchr memcmp memrchr stpcpy stpncpy strcat \
		strchrnul strcmp strcspn strlcpy strlen strncmp strrchr strspn
SIMD_STRING_C=	bcopy memmove memset strcpy strchr strlcat strncat strncpy \
		strnlen

SIMD_STRINGDIR:=	${.PARSEDIR}/simd

# Or the compiler makes a call of memset out of memset.
.for f in memmove_simd memset_simd mem_avx2
COPTS.${f}.c+=	-fno-builtin -momit-leaf-frame-pointer \
			${${ACTIVE_CC} == "gcc":? \
			    -fno-tree-loop-distribute-patterns :}
.endfor
COPTS.mem_avx2.c+=	-mavx2 -mvzeroupper

CPPFLAGS.strcspn_simd.S+=	-DARCHLEVEL_NO_BASELINE
CPPFLAGS.strspn_simd.S+=	-DARCHLEVEL_NO_BASELINE

# Names that only libc itself uses.
SIMD_HIDDEN=	memccpy memchr stpcpy stpncpy strchrnul strcspn strlcpy

.for f in ${SIMD_STRING}
SRCS+=		${f}_simd.S
CLEANFILES+=	${f}_simd.S
CPPFLAGS.${f}_simd.S+=	-I${SIMD_STRINGDIR}
${f}_simd.S: ${SIMD_STRINGDIR}/${f:S/bcmp/memcmp/}.S \
    ${SIMD_STRINGDIR}/amd64_archlevel.h
	${_MKTARGET_CREATE}
	{ \
	${"${f}" == "bcmp":?echo '#define memcmp bcmp';:} \
	echo '#include "${SIMD_STRINGDIR}/${f:S/bcmp/memcmp/}.S"'; \
	${"${SIMD_HIDDEN:M${f}}" != "":?echo '	.hidden __${f}';:} \
	${"${f}" == "strlcpy":?echo 'STRONG_ALIAS(_strlcpy, __strlcpy)';:} \
	} > ${.TARGET}
.endfor

SRCS+=		${SIMD_STRING_C:=_simd.c} mem_avx2.c
NO_SRCS+=	${SIMD_STRING:=.c} ${SIMD_STRING_C:=.c}
