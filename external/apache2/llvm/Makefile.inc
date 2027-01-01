#	$NetBSD: Makefile.inc,v 1.8 2023/06/04 17:48:05 lukem Exp $

# Everything below the host/ case is the retired LLVM 13 build (its
# version, revision and flags are those of LLVM 13): the build files
# that include it stop at the .error below, and steps 3 and 4 of the
# LLVM 23 plan replace them and this file with generated ones.
#
# host/, runtimes/, openmp/, offload/ and target/ are generated builds;
# their top directories only list the others, which read their own
# Makefile.inc instead of this file.  alternatives/ installs base LLVM's
# links, and ompdevice/ is written by hand for them.
.if ${.CURDIR:tA} == ${.PARSEDIR:tA}/host || \
    ${.CURDIR:tA} == ${.PARSEDIR:tA}/runtimes || \
    ${.CURDIR:tA} == ${.PARSEDIR:tA}/target || \
    ${.CURDIR:tA} == ${.PARSEDIR:tA}/openmp || \
    ${.CURDIR:tA} == ${.PARSEDIR:tA}/offload || \
    ${.CURDIR:tA} == ${.PARSEDIR:tA}/ompdevice || \
    ${.CURDIR:tA} == ${.PARSEDIR:tA}/alternatives
.include <bsd.own.mk>
.elif !defined(LLVM_TOPLEVEL_MK)
LLVM_TOPLEVEL_MK=

.include <bsd.own.mk>

# These LLVM 13 build files cannot build the LLVM 23 sources now under
# dist/; generated ones replace them (T1 steps 2 to 4 of the LLVM 23
# plan).  Until then the branch builds without LLVM: -c gcc, and
# MKLLVM=no MKLLVMRT=no MKLIBCXX=no (X11 builds turn MKLLVMRT on).
.error ${.PARSEDIR}: LLVM 13 build files; set MKLLVM=no MKLLVMRT=no MKLIBCXX=no

COMMON_REVISION=	249b40b558955afe5ac2b549edcf2d7f859c8cc9
CLANG_REVISION=		${COMMON_REVISION}
LLVM_REVISION=		${COMMON_REVISION}

LLVM_VERSION=		13.0.0
CLANG_VERSION=		13.0.0

CLANG_SRCDIR:=	${.PARSEDIR}/dist/clang
LLVM_SRCDIR:=	${.PARSEDIR}/dist/llvm
LLVM_TOPLEVEL:=	${.PARSEDIR}
CONFIG_DIR:=	${.PARSEDIR}/autoconf

CPPFLAGS+=	-I. -I${CLANG_SRCDIR}/include -I${LLVM_SRCDIR}/include

MODULES_CXXFLAGS=	-fmodules -fcxx-modules -Werror=incomplete-umbrella \
			-fmodules-validate-system-headers \
			-Xclang -fmodules-local-submodule-visibility \
			-fmodules-cache-path=${LLVM_MODULE_CACHE:Q}

.if defined(HOSTLIB) || defined(HOSTPROG) || defined(_BSD_HOSTINIT_MK_)
LLVM_INCLUDE_CONFIG=	${LLVM_TOOLCONF_OBJDIR}/config/include
CLANG_INCLUDE_CONFIG=	${LLVM_TOOLCONF_OBJDIR}/config/tools/clang/include
LLVM_INCLUDE_OBJDIR!=	cd ${NETBSDSRCDIR}/tools/llvm-include && ${PRINTOBJDIR}
LLVM_TOOLCONF_OBJDIR!=	cd ${NETBSDSRCDIR}/tools/llvm && ${PRINTOBJDIR}
LLVM_MODULE_CACHE=	${LLVM_TOOLCONF_OBJDIR}/module.cache
HOST_CPPFLAGS+=	${CPPFLAGS}
HOST_CXXFLAGS+=	-O2 -fno-rtti -fno-exceptions -fno-strict-aliasing
.sinclude "${LLVM_TOOLCONF_OBJDIR}/support-modules"
.if ${HOST_SUPPORTS_MODULES:Uno} == "yes"
HOST_CXXFLAGS+=	${MODULES_CXXFLAGS}
.endif
HOST_CXXFLAGS+=	-std=c++14
LLVM_TARGETS=	x86,powerpc,sparc,aarch64,arm,mips
.else
LLVM_INCLUDE_CONFIG=	${LLVM_TOPLEVEL}/config
CLANG_INCLUDE_CONFIG=	${LLVM_TOPLEVEL}/config
LLVM_INCLUDE_OBJDIR!=	cd ${LLVM_TOPLEVEL}/include && ${PRINTOBJDIR}
LLVM_MODULE_CACHE=	${LLVM_INCLUDE_OBJDIR}/module.cache
LLVM_TARGETS=	x86,powerpc,sparc,aarch64,arm,mips,amdgpu
CXXFLAGS+=		${${ACTIVE_CC} == "clang":? ${MODULES_CXXFLAGS} :}

CXXFLAGS+=	-std=c++14
.if ${MKDEBUG:Uno} != "no"
CXXFLAGS+=	-g1
.endif
CXXFLAGS+=	-fno-rtti -fno-exceptions ${${ACTIVE_CC} == "gcc" :? -fno-strict-aliasing :}
CXXFLAGS+=	-ffunction-sections -fdata-sections
LDFLAGS+=	-Wl,--gc-sections
DPADD+=		${LIBEXECINFO}
LDADD+=		-lexecinfo
.endif
CPPFLAGS+=	-I${LLVM_INCLUDE_OBJDIR} -I${LLVM_INCLUDE_CONFIG} \
		-I${CLANG_INCLUDE_CONFIG}

LLVM_PLATFORM=${MACHINE_GNU_ARCH}--netbsd

LLVM_CONFIGURE_ARGS=	\
	--enable-targets=${LLVM_TARGETS} \
	--with-c-include-dirs=/usr/include/clang-${CLANG_VERSION:R}:/usr/include \
	--disable-timestamps --prefix=/usr --sysconfdir=/etc/llvm \
	--with-clang-default-openmp-runtime=libomp \
	--with-llvm-srcdir=${LLVM_SRCDIR} \
	--with-clang-srcdir=${CLANG_SRCDIR} \
	--host=${LLVM_PLATFORM} --disable-compiler-version-checks \
	--disable-bindings llvm_cv_gnu_make_command=${MAKE}

.for tool in circo dot dotty fdp neato twopi xdot
LLVM_CONFIGURE_ARGS+= ac_cv_path_${tool:tu}="echo ${tool}"
.endfor

.endif
