#	$NetBSD$
#
# Copyright (c) 2027 The aiBSD contributors.
# SPDX-License-Identifier: BSD-2-Clause
#
# LLVM's OpenMP device runtime (openmp/device), which clang links into the
# code it offloads to AMD and NVIDIA GPUs: libompdevice.a for the device's
# link-time optimization and libomptarget-<arch>.bc for
# -fno-offload-lto, both in lib/<triple> beside clang, where it looks.
# Written after openmp/device/CMakeLists.txt.  The build's cross clang
# compiles it; nothing of ROCm or CUDA is needed.

NOMAN=		# defined

.include <bsd.own.mk>

OMPDEVDIST=	${NETBSDSRCDIR}/external/apache2/llvm/dist

OMPDEVSRCS=	Allocator.cpp Configuration.cpp Debug.cpp DeviceUtils.cpp \
		Kernel.cpp LibC.cpp Mapping.cpp Misc.cpp Parallelism.cpp \
		Reduction.cpp State.cpp Synchronization.cpp Tasking.cpp \
		Workshare.cpp

# The vectorizer runs once the runtime is linked into a program: before,
# it gets in the way of optimizing accesses to the shared state.
OMPDEVFLAGS=	-O3 -DNDEBUG -std=c++17 -flto -fvisibility=hidden \
		-nogpulib -nostdlibinc -fno-rtti -fno-exceptions \
		-fconvergent-functions -Wno-unknown-cuda-version \
		-mllvm -vectorize-slp=false -DSHARED_SCRATCHPAD_SIZE=512 \
		-I${OMPDEVDIST}/openmp/device/include -I${OMPDEVDIST}/libc \
		-I${OMPDEVDIST}/offload/include

OMPDEVARCHS=		amdgpu nvptx
OMPDEVTRIPLE.amdgpu=	amdgcn-amd-amdhsa
# The code object version is the program's.
OMPDEVFLAGS.amdgpu=	-Xclang -mcode-object-version=none
OMPDEVTRIPLE.nvptx=	nvptx64-nvidia-cuda
OMPDEVFLAGS.nvptx=	--cuda-feature=+ptx63

OMPDEVLLVMLINK=	${TOOLDIR}/bin/${_TOOL_PREFIX}llvm-link
OMPDEVLLVMAR=	${TOOLDIR}/bin/${_TOOL_PREFIX}llvm-ar

.for a in ${OMPDEVARCHS}
.for s in ${OMPDEVSRCS}
${a}.${s:R}.o.bc: ${OMPDEVDIST}/openmp/device/src/${s}
	${_MKTARGET_COMPILE}
	${TOOL_CXX.clang} --target=${OMPDEVTRIPLE.${a}} ${OMPDEVFLAGS} \
	    ${OMPDEVFLAGS.${a}} -MD -MF ${.TARGET}.d \
	    -c ${OMPDEVDIST}/openmp/device/src/${s} -o ${.TARGET}
.-include "${a}.${s:R}.o.bc.d"
CLEANFILES+=	${a}.${s:R}.o.bc ${a}.${s:R}.o.bc.d
.endfor

# One module of them all, as upstream links it, and an archive of it
# alone: the device's link takes the whole runtime or none of it.
libomptarget-${a}.bc: ${OMPDEVSRCS:R:S/^/${a}./:S/$/.o.bc/}
	${_MKTARGET_LINK}
	${OMPDEVLLVMLINK} -o ${.TARGET} ${OMPDEVSRCS:R:S/^/${a}./:S/$/.o.bc/}
${a}.libompdevice.a: libomptarget-${a}.bc
	${_MKTARGET_BUILD}
	rm -f ${.TARGET}
	${OMPDEVLLVMAR} rcs ${.TARGET} libomptarget-${a}.bc

OMPDEVDIR.${a}=	/usr/lib/llvm-23/lib/${OMPDEVTRIPLE.${a}}
FILES+=		libomptarget-${a}.bc ${a}.libompdevice.a
FILESDIR_libomptarget-${a}.bc=	${OMPDEVDIR.${a}}
FILESDIR_${a}.libompdevice.a=	${OMPDEVDIR.${a}}
FILESNAME_${a}.libompdevice.a=	libompdevice.a
.endfor
CLEANFILES+=	${FILES}

realall: ${FILES}

# No program: for the files, and the targets of the walk over the tree.
.include <bsd.prog.mk>
