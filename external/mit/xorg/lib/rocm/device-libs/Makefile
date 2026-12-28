#	$NetBSD$
#
# ROCm's libraries of GPU code, as LLVM bitcode: OpenCL C's functions, the
# maths and kernel libraries under them, and one small library for each
# compiler option and GPU version (oclc).  clang links them into HIP and
# OpenCL code.  Written after upstream's cmake/OCL.cmake; patched/ and
# patched.mk are made by `tools/import/vendor patched
# ${X11SRCDIR}/external/mit/rocm-llvm'.

NOMAN=		# defined

.include "../rocm.mk"

IMPORT_SRCDIR=	${ROCM_LLVM}/dist
DLSRC=		${IMPORT_SRCDIR}/device-libs

.include "${.PARSEDIR}/patched.mk"

OCLFLAGS=	-x cl -Xclang -cl-std=CL2.0 -target ${ROCM_TRIPLE} \
		-fvisibility=hidden -fomit-frame-pointer \
		-Xclang -finclude-default-header \
		-Xclang -fexperimental-strict-floating-point \
		-Xclang -fdenormal-fp-math=dynamic \
		-nogpulib -cl-no-stdinc -Xclang -mcode-object-version=none \
		-Werror -Wno-error=atomic-alignment ${PATCHED_FLAGS}

# Upstream takes every source in these directories.
DLLIBS=		ocml ockl opencl hip asanrtl
DLINC.ocml=	irif/inc oclc/inc ocml/inc ocml/src
DLINC.ockl=	irif/inc oclc/inc ockl/inc
DLINC.opencl=	opencl/src/integer opencl/src/workgroup ocml/inc ockl/inc \
		oclc/inc
DLINC.hip=	ocml/inc ockl/inc
DLINC.asanrtl=	irif/inc oclc/inc ockl/inc asanrtl/inc asanrtl/src
DLINC.oclc=	oclc/inc

DLFLAGS.ocml.native_logF=	-fapprox-func
DLFLAGS.ocml.native_expF=	-fapprox-func
DLFLAGS.ocml.sqrtF=		-cl-fp32-correctly-rounded-divide-sqrt
DLFLAGS.ockl.gaaf=		-munsafe-fp-atomics

.for l in ${DLLIBS} oclc
DLSRCS.${l}!=	cd ${DLSRC}/${l}/src && echo *.cl */*.cl *.ll
.for s in ${DLSRCS.${l}:N\**:O}
.if ${s:E} == "ll"
DLOBJS.${l}+=	${DLSRC}/${l}/src/${s}
.else
DLOBJS.${l}+=	${l}.${s:T:R}.o.bc
${l}.${s:T:R}.o.bc: ${DLSRC}/${l}/src/${s} patched.yaml
	${_MKTARGET_COMPILE}
	${ROCM_CLANG} ${DLINC.${l}:S,^,-I${DLSRC}/,} ${OCLFLAGS} \
	    ${DLFLAGS.${l}.${s:T:R}} -MD -MF ${.TARGET}.d \
	    -emit-llvm -c ${DLSRC}/${l}/src/${s} -o ${.TARGET}
.-include "${l}.${s:T:R}.o.bc.d"
.endif
.endfor
.endfor

# One library of each oclc source.
.for o in ${DLOBJS.oclc:R:R:E}
DLLIBS+=		oclc_${o}
DLOBJS.oclc_${o}=	oclc.${o}.o.bc
.endfor

.for l in ${DLLIBS}
FILES+=		${l}.bc
${l}.bc: ${DLOBJS.${l}}
	${_MKTARGET_LINK}
	${ROCM_LLVM_LINK} -o ${l}.link0.bc ${DLOBJS.${l}}
	${ROCM_LLVM_LINK} -internalize -only-needed -o ${l}.lib.bc \
	    ${l}.link0.bc
	${ROCM_PREPARE_BUILTINS} -o ${.TARGET} ${l}.lib.bc
	rm -f ${l}.link0.bc ${l}.lib.bc
.endfor
FILESDIR=	${ROCMBITCODEDIR}

# The CMake package (cmake/Packages.cmake).
DLPACKAGE=	AMDDeviceLibsConfig.cmake
FILES+=		${DLPACKAGE}
FILESDIR_${DLPACKAGE}=	${ROCMLIBDIR}/cmake/AMDDeviceLibs
${DLPACKAGE}: ${DLSRC}/${DLPACKAGE}.in ${.PARSEDIR}/Makefile
	${_MKTARGET_CREATE}
	{ \
	    ${TOOL_SED} -e '/^@AMD_DEVICE_LIBS_PREFIX_CODE@/,$$d' ${.ALLSRC:M*.in}; \
	    echo 'get_filename_component(AMD_DEVICE_LIBS_PREFIX'; \
	    echo '  "$${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)'; \
	    for l in ${DLLIBS:O}; do \
		echo "add_library($$l STATIC IMPORTED)"; \
		echo "set_target_properties($$l PROPERTIES IMPORTED_LOCATION"; \
		echo "  \"\$${AMD_DEVICE_LIBS_PREFIX}/amdgcn/bitcode/$$l.bc\")"; \
	    done; \
	    ${TOOL_SED} -e '1,/^@AMD_DEVICE_LIBS_TARGET_CODE@/d' \
		-e 's/@AMDGCN_LIB_LIST@/${DLLIBS:O:ts;}/' ${.ALLSRC:M*.in}; \
	} > ${.TARGET}.tmp && mv ${.TARGET}.tmp ${.TARGET}

realall: ${FILES}
CLEANFILES+=	${FILES} *.o.bc *.o.bc.d *.link0.bc *.lib.bc *.tmp

.include <bsd.prog.mk>
