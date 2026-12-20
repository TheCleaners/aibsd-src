#	$NetBSD$
#
# LLVM's host build: the cross clang and lld, the LLVM binary tools,
# the tblgen programs and clang's resource headers, built by the
# Makefiles generated from LLVM's CMake build into
# external/apache2/llvm/host (see its import.conf), and installed here
# under the tools' names.

.include <bsd.hostinit.mk>

LLVMHOST=	${NETBSDSRCDIR}/external/apache2/llvm/host
HOST_BINDIR?=	${TOOLDIR}/bin

# The generated tree orders its own directories (SUBDIR with .WAIT).
.for t in obj clean cleandir
${t}: llvmhost-${t}
llvmhost-${t}: .PHONY .MAKE
	cd ${LLVMHOST} && ${MAKE} ${t}
.endfor
realall: .PHONY .MAKE
	cd ${LLVMHOST} && ${MAKE} dependall

# Programs: <name in the generated tree> <installed name>.
LLVM_PROGS=	clang:${MACHINE_GNU_PLATFORM}-clang \
		lld:${MACHINE_GNU_PLATFORM}-ld.lld \
		llvm-tblgen:${_TOOL_PREFIX}llvm-tblgen \
		llvm-min-tblgen:${_TOOL_PREFIX}llvm-min-tblgen \
		clang-tblgen:${_TOOL_PREFIX}clang-tblgen
.for t in ar nm objcopy objdump readobj size strings symbolizer cxxfilt \
    dwarfdump mc
LLVM_PROGS+=	llvm-${t}:${_TOOL_PREFIX}llvm-${t}
.endfor
# Names a program also answers to (the driver reads its own name).
LLVM_LINKS=	${MACHINE_GNU_PLATFORM}-clang:${MACHINE_GNU_PLATFORM}-clang++ \
		${MACHINE_GNU_PLATFORM}-clang:${MACHINE_GNU_PLATFORM}-clang-cpp

# <unwind.h> belongs to the unwinder (the sysroot's, libunwind's):
# clang's would hide it, so it is not installed.
_RESOURCE_INSTALL=	_inst() { case $$2 in (*/unwind.h) return 0;; esac; \
			    ${HOST_INSTALL_FILE} -m ${NONBINMODE} "$$@"; }; _inst

realinstall: .PHONY .MAKE
	mkdir -p ${HOST_BINDIR}
.for p in ${LLVM_PROGS}
	${_MKMSG_INSTALL} ${HOST_BINDIR}/${p:C/.*://}
	${HOST_INSTALL_FILE} -m ${BINMODE} \
	    $$(cd ${LLVMHOST}/${p:C/:.*//} && ${PRINTOBJDIR})/${p:C/:.*//} \
	    ${HOST_BINDIR}/${p:C/.*://}
.endfor
.for l in ${LLVM_LINKS}
	${HOST_INSTALL_SYMLINK} ${l:C/:.*//} ${HOST_BINDIR}/${l:C/.*://}
.endfor
	cd ${LLVMHOST}/clang-resource-headers && ${MAKE} \
	    IMPORT_FILES_PREFIX=${TOOLDIR} \
	    IMPORT_INSTALL_FILE=${_RESOURCE_INSTALL:q} \
	    install-files
	# The resource directory comes before the sysroot's /usr/include,
	# and clang's tgmath.h covers C99 only: libm's takes its place.
	${HOST_INSTALL_FILE} -m ${NONBINMODE} ${NETBSDSRCDIR}/include/tgmath.h \
	    $$(${HOST_BINDIR}/${MACHINE_GNU_PLATFORM}-clang \
	    -print-resource-dir)/include/tgmath.h
	# float.h and stdarg.h: header-macro files with the C23 macros
	# clang lacks (external/apache2/llvm/resource-headers).
.for h in __float_header_macro.h __stdarg_header_macro.h
	${HOST_INSTALL_FILE} -m ${NONBINMODE} \
	    ${NETBSDSRCDIR}/external/apache2/llvm/resource-headers/${h} \
	    $$(${HOST_BINDIR}/${MACHINE_GNU_PLATFORM}-clang \
	    -print-resource-dir)/include/${h}
.endfor

.include <bsd.obj.mk>
