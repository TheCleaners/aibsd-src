#	$NetBSD$

# The parts of the C++ library whose ABI upstream does not promise to
# keep: std::stacktrace, contracts, std::breakpoint(), text_encoding.
# Programs link them from this library, with -lstdc++exp.

REQUIRETOOLS=	yes
NOLINT=		# defined
NOPIC=		# defined
NOPROFILE=	# defined
UNSUPPORTED_COMPILER.clang=	# defined

.include <bsd.init.mk>

GCC_MACHINE_ARCH?=${MACHINE_ARCH:S/earmv5/earm/}
STDCXXDIR=	${.CURDIR}/../libstdc++-v3
DEFSMK=		${STDCXXDIR}/arch/${GCC_MACHINE_ARCH}/defs.mk

LIB=		stdc++exp

.if exists(${DEFSMK}) && ${MKGCC} != "no"
.include "${.CURDIR}/../libsupc++/Makefile.common"

GLIBCXX_SRCDIR=	${DIST}/libstdc++-v3

SRCS=		contract26.cc ${G_CPP23_SOURCES} ${G_CPP26_SOURCES}

COPTS.contract26.cc+=	-std=gnu++26 -fcontracts
COPTS.text_encoding.cc+=	-std=gnu++26

# Shared libraries can use it as well.
CFLAGS+=	-fPIC
CXXFLAGS+=	-fPIC -fno-implicit-templates ${G_SECTION_FLAGS}

.for f in ${G_LIBBACKTRACE_SOURCES} ${G_LIBBACKTRACE_DEPS}
. if ${f} == "cp-demangle.c"
BUILDSYMLINKS+=	${DIST}/libiberty/${f} std_stacktrace-${f}
CPPFLAGS.std_stacktrace-${f}+= \
	-I${.CURDIR}/../libiberty/arch/${GCC_MACHINE_ARCH} \
	-I${DIST}/libiberty
. else
BUILDSYMLINKS+=	${DIST}/libbacktrace/${f} std_stacktrace-${f}
CPPFLAGS.std_stacktrace-${f}+= \
	-I${.CURDIR}/../libbacktrace/arch/${GCC_MACHINE_ARCH} \
	-I${DIST}/libbacktrace
. endif
SRCS+=	std_stacktrace-${f}
CPPFLAGS.std_stacktrace-${f}+= \
	-include ${GLIBCXX_SRCDIR}/src/libbacktrace/backtrace-rename.h
COPTS.std_stacktrace-${f}+=	-funwind-tables
.endfor
COPTS.std_stacktrace-cp-demangle.c+=	-Wno-stack-protector

.include "../Makefile.gthr"

.include <bsd.lib.mk>

.PATH:	${GLIBCXX_SRCDIR}/src/c++23 \
	${GLIBCXX_SRCDIR}/src/c++26 \
	${GLIBCXX_SRCDIR}/src/experimental

${OBJS}: ${DEFSMK}
.else
.include <bsd.prog.mk> # do nothing
.endif
