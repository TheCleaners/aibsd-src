#	$NetBSD$
#
# For all of ROCm's directories, included first by their Makefile.inc.

# Always built with the tools' clang, also where gcc is the system's
# compiler: GPU code is clang's only, LLVM's C++ interface is on libc++,
# and patched files are put in place by clang's -ivfsoverlay.
UNSUPPORTED_COMPILER.gcc=
UNSUPPORTED_COMPILER.pcc=
AVAILABLE_COMPILER=	clang

.include <bsd.own.mk>

# No _g.a libraries: the sources mean other things by DEBUG.
MKDEBUGLIB:=		no

.if ${MKLLVM} == "no"
.error ROCm needs MKLLVM=yes
.endif

ROCM_LLVM=		${X11SRCDIR}/external/mit/rocm-llvm
ROCM_SYSTEMS=		${X11SRCDIR}/external/mit/rocm-systems

# The one place that says where ROCm is installed; what is compiled into
# its libraries comes from here (ROCM_LIBDIR).
ROCMDIR=		${X11ROOTDIR}
ROCMLIBDIR=		${X11USRLIBDIR}
ROCMBITCODEDIR=		${ROCMDIR}/amdgcn/bitcode

# Compiling for the GPU.
ROCM_CLANG=		${TOOL_CC.clang}
ROCM_TRIPLE=		amdgcn-amd-amdhsa
ROCM_LINK=		--ld-path=${TOOLDIR}/bin/${MACHINE_GNU_PLATFORM}-ld.lld
ROCM_LLVM_LINK=		${TOOLDIR}/bin/${_TOOL_PREFIX}llvm-link
ROCM_LLVM_MC=		${TOOLDIR}/bin/${_TOOL_PREFIX}llvm-mc
ROCM_LLVM_OBJCOPY=	${TOOLDIR}/bin/${_TOOL_PREFIX}llvm-objcopy
ROCM_PREPARE_BUILTINS=	${TOOLDIR}/bin/${_TOOL_PREFIX}prepare-builtins
ROCM_BITCODE_OBJ!=	cd ${.PARSEDIR}/device-libs && ${PRINTOBJDIR}

ROCM_LLVM_LIBDIR=	${DESTDIR}/usr/lib/llvm-23/lib
ROCM_LLVM_CPPFLAGS=	-isystem ${DESTDIR}/usr/lib/llvm-23/include

# Its assertions and messages name source files (__FILE__): not where
# they were built.
CPPFLAGS+=		-fmacro-prefix-map=${X11SRCDIR}=/usr/xsrc \
			-fmacro-prefix-map=${NETBSDSRCDIR}=/usr/src

# What a generated directory's Makefile.inc has in common (vendor cmake).
IMPORT_INSTALL_PREFIX=	${ROCMDIR}
LIBDIR=			${ROCMLIBDIR}
IMPORT_FILES_PREFIX=	${DESTDIR}${ROCMDIR}
IMPORT_INSTALL_FILE=	${INSTALL_FILE} -o ${BINOWN} -g ${BINGRP} \
			-m ${NONBINMODE}
IMPORT_INSTALL_PROGRAM=	${INSTALL_FILE} -o ${BINOWN} -g ${BINGRP} \
			-m ${BINMODE}
.if !empty(.CURDIR:T:Minstall-*)
install: install-files
includes: .PHONY
.endif
_ROCM_X11LIBDIR=	${DESTDIR}${X11USRLIBDIR}
.for l in drm drm_amdgpu amd_comgr hsa-runtime64 GL
IMPORT_LIB.${l}=	${_ROCM_X11LIBDIR}/lib${l}.so
.endfor
.for l in elf rt z zstd
IMPORT_LIB.${l}=		${DESTDIR}/usr/lib/lib${l}.so
.endfor

# No path of the build may be in what is installed (debug information
# apart).  realall has no commands of its own: these run when all is made.
_ROCM_NOPATHS=	${DESTDIR} ${X11SRCDIR} ${NETBSDSRCDIR} ${.OBJDIR} ${TOOLDIR}
realall:
	@for f in *.so.* *.a ${.CURDIR:T}; do \
		case $$f in *.map|*.debug) continue ;; esac; \
		if [ -h $$f ] || ! [ -f $$f ]; then continue; fi; \
		${ROCM_LLVM_OBJCOPY} --strip-debug $$f nopaths.tmp || exit 1; \
		for p in ${_ROCM_NOPATHS:N/usr/src:N/usr/xsrc:O:u}; do \
			if LC_ALL=C ${TOOL_GREP} -a -q -F -e "$$p" nopaths.tmp; then \
				echo "$$f has the build's path $$p" >&2; \
				rm -f nopaths.tmp; exit 1; \
			fi; \
		done; \
	done; rm -f nopaths.tmp
