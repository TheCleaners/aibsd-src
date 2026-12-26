# Build the compiler with a recorded profile of itself at work.
#
# Copyright (c) 2026 The aiBSD contributors
# SPDX-License-Identifier: BSD-2-Clause
#
# profile/ARCH.tar.xz has the counters (.gcda) of the object files of each
# directory below, see profile/README.  A function whose control flow has
# changed since then is compiled as if there were no profile.
#
# MKGCCPROFILE=no		build without it
# GCCPROFILE_RECORD=yes		build programs that record one
#
# MKGCCLTO=yes optimises over all files when cc1 and cc1plus are linked.
# GCCLTO_JOBS is the number of processes for each of them.

.ifndef _EXTERNAL_GPL3_GCC_MAKEFILE_PROFILE_
_EXTERNAL_GPL3_GCC_MAKEFILE_PROFILE_=1

GCCPROFILE_DIRS=	backend cc1 cc1plus common common-target \
			libbacktrace libcody libcpp libdecnumber libiberty
GCCPROFILE_DIR:=		${GCCPROFILE_DIRS:M${.CURDIR:T}}
GCCPROFILE_FILE:=	${.PARSEDIR}/profile/${GCC_MACHINE_ARCH}.tar.xz

.if !empty(GCCPROFILE_DIR) && ${ACTIVE_CC} == "gcc"
.if ${GCCPROFILE_RECORD:Uno} != "no"

GCCPROFILE_FLAGS=	-fprofile-generate -fprofile-update=prefer-atomic
LDFLAGS+=		-fprofile-generate

# With a profile other calls are inlined, and the warnings that follow values
# through the code find other things that cannot happen.
.elif ${MKGCCPROFILE:Uyes} != "no" && exists(${GCCPROFILE_FILE}) && \
    !defined(EXTERNAL_TOOLCHAIN)

GCCPROFILE_FLAGS=	-fprofile-use -fprofile-correction \
			-Wno-missing-profile -Wno-coverage-mismatch \
			-Wno-error=maybe-uninitialized \
			-Wno-error=format-truncation \
			-Wno-error=format-overflow \
			-Wno-error=stringop-overflow \
			-Wno-error=stringop-overread \
			-Wno-error=stringop-truncation \
			-Wno-error=array-bounds \
			-Wno-error=restrict \
			-Wno-error=nonnull \
			-Wno-error=dangling-pointer \
			-Wno-error=use-after-free \
			-Wno-error=free-nonheap-object
DPSRCS+=		gccprofile.stamp
CLEANFILES+=		gccprofile.stamp *.gcda

gccprofile.stamp: ${GCCPROFILE_FILE}
	${_MKTARGET_CREATE}
	rm -f ${.TARGET} *.gcda
	${TOOL_XZ} -dc ${GCCPROFILE_FILE} > ${.TARGET}.tmp
	${TOOL_PAX} -r -s ',^${GCCPROFILE_DIR}/,,' \
	    -f ${.TARGET}.tmp '${GCCPROFILE_DIR}/*'
	mv ${.TARGET}.tmp ${.TARGET}

.endif

# The objects have ordinary code as well: the libraries are made with an ar
# that needn't know about the other kind.
.if ${MKGCCLTO:Uno} != "no" && ${GCCPROFILE_RECORD:Uno} == "no"
GCCLTO_JOBS?=		4
GCCPROFILE_FLAGS+=	-flto=${GCCLTO_JOBS} -ffat-lto-objects
.endif

CFLAGS+=	${GCCPROFILE_FLAGS}
CXXFLAGS+=	${GCCPROFILE_FLAGS}
.endif

.endif
