#	$NetBSD$

# NVIDIA's open kernel modules: included by the Makefiles of
# sys/modules/nvidia, nvidia_modeset, nvidia_drm and nvidia_uvm, after
# their srcs.mk and before <bsd.kmodule.mk>.
#
# A module has up to three parts:
#
#	SRCS		our side: autoconf and module(9), compiled like any
#			other module on the drm2 Linux layer
#	NV_OPEN_SRCS	NVIDIA's interface to the Linux kernel
#			(dist/kernel-open), and NV_GLUE_SRCS, what it needs
#			that the layer does not have
#	NV_CORE_SRCS	NVIDIA's part that is the same on all systems
#			(dist/src), compiled with the flags of its own
#			Makefile and without any kernel header, and linked
#			into _core.o as that Makefile does: dropping what the
#			names in exports_link_command.txt do not reach
#
# _core.o's names are local but for NV_CORE_KEEP.  With NV_KEEP set, the
# last two parts are linked into _nvidia.o first, and only the names in
# NV_KEEP stay global: the modules have many names in common, and share
# some with the kernel.

_NV_KO=		${NVIDIA_OPEN}/dist/kernel-open

# The lists of names to keep are in these.
_NV_MK=		${.CURDIR}/Makefile ${.CURDIR}/srcs.mk

# NVIDIA's sources make no CTF: the compiler would have to describe the
# types of 1400 files.
NOCTF=		# defined

##### Our side and NVIDIA's interface: the drm2 Linux layer's flags
_NV_CPPFLAGS:=	${CPPFLAGS}
_NV_COPTS:=	${COPTS}
CPPFLAGS=
COPTS=
.include "${S}/modules/drmkms/Makefile.inc"
_NV_LAYER_CPPFLAGS:=	${CPPFLAGS}
CPPFLAGS:=	${_NV_CPPFLAGS}
COPTS:=		${_NV_COPTS}

.for f in ${SRCS}
COPTS.${f}+=	-fwrapv ${DRM_LINUX_CWARNFLAGS}
CPPFLAGS.${f}+=	${_NV_LAYER_CPPFLAGS} -DNV_VERSION_STRING='"${NV_VERSION}"'
.endfor

# The tree's flags that make other code than NVIDIA's makefiles ask for.
# NVIDIA's sources are compiled as NVIDIA tests them.
_NV_NOTREE=	-ftrivial-auto-var-init=uninitialized \
		-fdelete-null-pointer-checks -fomit-frame-pointer \
		${${ACTIVE_CC} == "gcc":?-fzero-init-padding-bits=standard:}

# __FILE__ as upstream's makefiles have it, not a path of the building
# machine.  (The last match counts.)
_NV_FILES=	-fmacro-prefix-map=${NVIDIA_OPEN}/= \
		-fmacro-prefix-map=${NVIDIA_OPEN}/dist/src/=../
.if defined(NV_CORE_DIR)
_NV_FILES+=	-fmacro-prefix-map=${NV_CORE_DIR}/=
.endif

# As kernel-open/Kbuild.
_NV_OPEN_COPTS=	${_NV_NOTREE} ${_NV_FILES} -O2 -std=gnu11 -fwrapv -fno-strict-aliasing -w
_NV_OPEN_CPPFLAGS= \
	-I${NVIDIA_OPEN}/include \
	${_NV_LAYER_CPPFLAGS} \
	-idirafter ${NVIDIA_OPEN}/empty \
	-I${_NV_KO}/common/inc -I${_NV_KO} \
	-DMODULE -DNVRM -DNV_VERSION_STRING='"${NV_VERSION}"' \
	-DNV_KERNEL_INTERFACE_LAYER -D_LINUX_ -DNVIDIA_UVM_ENABLED \
	-DNVIDIA_UNDEF_LEGACY_BIT_MACROS -DLinux -DNV_UVM_ENABLE \
	-DLIBSPDM_CONFIG='"nvspdm_rmconfig.h"' \
	-DCONFIG_PCI_MSI=1 -DCONFIG_X86_LOCAL_APIC=1 \
	-UDEBUG -U_DEBUG -DNDEBUG

.for f in ${NV_OPEN_SRCS} ${NV_GLUE_SRCS}
COPTS.${f}+=	${_NV_OPEN_COPTS} ${NV_OPEN_COPTS}
CPPFLAGS.${f}+=	${_NV_OPEN_CPPFLAGS} ${NV_OPEN_CPPFLAGS} \
		-include ${NVIDIA_OPEN}/include/${NV_GLUE_H.${f}:U${NV_GLUE_H}}
.endfor
_NV_OPEN_OBJS=	${NV_OPEN_SRCS:R:S/$/.o/} ${NV_GLUE_SRCS:R:S/$/.o/}

##### NVIDIA's common part
.if !empty(NV_CORE_SRCS)
# Retpolines, which clang spells differently.  Both call the kernel's
# __x86_indirect_thunk_*.
_NV_CORE_CFLAGS=	${${ACTIVE_CC} == "clang":? \
	${NV_CORE_CFLAGS:N-mindirect-branch*} -mretpoline-external-thunk : \
	${NV_CORE_CFLAGS}}

.for f in ${NV_CORE_SRCS}
COPTS.${f}+=	${_NV_NOTREE} ${_NV_FILES} -fno-wrapv ${_NV_CORE_CFLAGS} -w
CPPFLAGS.${f}+=	${NV_CORE_CPPFLAGS} -I${NVIDIA_OPEN}/core
.endfor
.for f in ${NV_CORE_SRCS:M*.c}
COPTS.${f}+=	${NV_CORE_CSTD}
.endfor
.for f in ${NV_CORE_SRCS:M*.cpp}
COPTS.${f}+=	${NV_CORE_CXXSTD}
.endfor
_NV_CORE_OBJS=	${NV_CORE_SRCS:R:S/$/.o/}

# Files the core holds as they are, compressed; it has its own xz
# decoder and finds them as _binary_NAME_xz_start and _end.
.for b in ${NV_CORE_BLOBS}
${b}.xz: ${NV_CORE_BLOB.${b}}
	${_MKTARGET_CREATE}
	XZ_OPT= XZ_DEFAULTS= ${TOOL_XZ} -6 -ce -C none < ${NV_CORE_BLOB.${b}} > ${.TARGET}.tmp
	${MV} ${.TARGET}.tmp ${.TARGET}
${b}.xz.o: ${b}.xz
	${_MKTARGET_CREATE}
	${LD} -r -z noexecstack --format=binary -o ${.TARGET}.tmp ${b}.xz
	${OBJCOPY} --rename-section \
	    .data=.rodata,contents,alloc,load,data,readonly \
	    ${.TARGET}.tmp ${.TARGET}
	rm -f ${.TARGET}.tmp
_NV_CORE_OBJS+=	${b}.xz.o
CLEANFILES+=	${b}.xz ${b}.xz.o ${b}.xz.tmp ${b}.xz.o.tmp
.endfor

_NV_CORE_EXPORTS=	${NV_CORE_DIR}/exports_link_command.txt

_core.o: ${_NV_CORE_OBJS} ${NV_CORE_LDSCRIPT} ${_NV_CORE_EXPORTS} ${_NV_MK}
	${_MKTARGET_LINK}
	${LD} -r --gc-sections ${NV_CORE_LDFLAGS} -T ${NV_CORE_LDSCRIPT} \
	    -o ${.TARGET}.tmp ${_NV_CORE_OBJS} @${_NV_CORE_EXPORTS}
	${OBJCOPY} --remove-section=.note.gnu.property \
	    ${NV_CORE_KEEP:D--wildcard ${NV_CORE_KEEP:@k@--keep-global-symbol='${k}'@}} \
	    ${.TARGET}.tmp ${.TARGET}
	rm -f ${.TARGET}.tmp
CLEANFILES+=	_core.o _core.o.tmp
_NV_CORE_O=	_core.o
.endif

##### The module's objects
.if !empty(NV_KEEP)
_nvidia.o: ${_NV_OPEN_OBJS} ${_NV_CORE_O} ${_NV_MK}
	${_MKTARGET_LINK}
	${LD} -r -o ${.TARGET}.tmp ${_NV_OPEN_OBJS} ${_NV_CORE_O}
	${OBJCOPY} ${NV_KEEP:@k@--keep-global-symbol=${k}@} \
	    ${.TARGET}.tmp ${.TARGET}
	rm -f ${.TARGET}.tmp
CLEANFILES+=	_nvidia.o _nvidia.o.tmp
OBJS+=		_nvidia.o
.else
OBJS+=		${_NV_OPEN_OBJS} ${_NV_CORE_O}
.endif

# These are no SRCS, because their objects are not the module's: list
# them where <bsd.dep.mk> finds them.
STATICSRCS+=	${NV_OPEN_SRCS} ${NV_GLUE_SRCS} ${NV_CORE_SRCS}
CLEANFILES+=	${_NV_OPEN_OBJS} ${_NV_CORE_OBJS}
