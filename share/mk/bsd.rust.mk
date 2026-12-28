#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#
# Crates in Rust, compiled with rustc alone (MKRUST=yes); see
# bsd.README.  One Makefile may hold many crates, so that make(1) runs
# them side by side in the order their dependencies allow.

.if !defined(_BSD_RUST_MK_)
_BSD_RUST_MK_=1

.include <bsd.init.mk>

.if ${MKRUST} == "no"
.error <bsd.rust.mk> is for MKRUST=yes
.endif

##### Default values
# One thread per rustc: how many run at once is make's -j.
RUSTFLAGS_COMMON=	-C codegen-units=1 -C embed-bitcode=no

.if ${MKDEBUG:Uno} != "no" || !empty(DBG:M-g*)
_RUST_DEBUG=	2
.else
_RUST_DEBUG=	0
.endif

# DBG lowers the optimization a crate asks for, as it does for C.
.if !empty(DBG:M-O[01])
_RUST_DBGOPT=	${DBG:M-O[01]:S/-O//:[-1]}
.endif

_RUST_CPU=	${CPUFLAGS:M-march=*:[-1]:S/-march=//}

# File names in messages and debug information, as REPROFLAGS has them.
.if ${MKREPRO:Uno} == "yes"
_RUST_REMAP=	--remap-path-prefix=${NETBSDSRCDIR}=/usr/src
_RUST_REMAP+=	--remap-path-prefix=${X11SRCDIR}=/usr/xsrc
_RUST_REMAP+=	--remap-path-prefix=${.OBJDIR}=/usr/obj
.endif

# The build host's crates link with its compiler, whose arguments come
# after rustc's.
_RUST_HOSTCC=	${HOST_CC:Nccache:N*/ccache:Ndistcc:N*/distcc}
_RUST_HOSTFLAGS=-C linker=${_RUST_HOSTCC:[1]} \
		${"${_RUST_HOSTCC:[#]}" == "1":?:${_RUST_HOSTCC:[2..-1]:S/^/-C link-arg=/}}

##### Build rules
.for _c in ${RUST_CRATES}
_RUST_NAME.${_c}:=	${RUST_NAME.${_c}:U${_c}}
_RUST_TYPE.${_c}:=	${RUST_TYPE.${_c}:Urlib}
.  if ${_RUST_TYPE.${_c}} == "rlib"
_RUST_EXT.${_c}=	rlib
.  elif ${_RUST_TYPE.${_c}} == "staticlib"
_RUST_EXT.${_c}=	a
.  elif ${_RUST_TYPE.${_c}} == "proc-macro"
_RUST_EXT.${_c}=	so
RUST_HOST.${_c}?=	yes
.  else
.    error RUST_TYPE.${_c}: rlib, staticlib or proc-macro, not "${_RUST_TYPE.${_c}}"
.  endif
.  if !defined(RUST_SRC.${_c})
.    error No RUST_SRC.${_c}
.  endif

.  if ${RUST_HOST.${_c}:Uno} != "no"
_RUST_DIR.${_c}=	host/
_RUST_FLAGS.${_c}=	${_RUST_HOSTFLAGS} -C opt-level=0 -L host
.  else
_RUST_DIR.${_c}=	# empty
_RUST_FLAGS.${_c}=	--target ${RUST_TARGET} \
			-C opt-level=${_RUST_DBGOPT:U${RUST_OPT.${_c}:U2}} \
			-C debuginfo=${_RUST_DEBUG} \
			${_RUST_CPU:%=-C target-cpu=%} \
			-L . -L host
.  endif
_RUST_OUT.${_c}:=	${_RUST_DIR.${_c}}lib${_RUST_NAME.${_c}}.${_RUST_EXT.${_c}}
_RUST_OUTS+=		${_RUST_OUT.${_c}}
.  if !empty(RUST_FILES.${_c})
# Sources of several places, in the one directory modules are found in.
_RUST_SRC.${_c}:=	${_c}.src/${RUST_SRC.${_c}}
.    for _f in ${RUST_FILES.${_c}}
${_c}.src/${_f:C/=.*//}: ${_f:C/^[^=]*=//}
	${_MKTARGET_CREATE}
	@mkdir -p ${.TARGET:H}
	cp -f ${.ALLSRC} ${.TARGET}
_RUST_IN.${_c}+=	${_c}.src/${_f:C/=.*//}
CLEANFILES+=		${_c}.src/${_f:C/=.*//}
.    endfor
.  else
_RUST_SRC.${_c}=	${RUST_SRC.${_c}}
.  endif
_RUST_DEPFILES+=	${_RUST_OUT.${_c}}.d
.endfor

.for _c in ${RUST_CRATES}
.  for _d in ${RUST_DEPS.${_c}}
.    if !defined(_RUST_OUT.${_d})
.      error RUST_DEPS.${_c}: ${_d} is not in RUST_CRATES
.    endif
_RUST_IN.${_c}+=	${_RUST_OUT.${_d}}
_RUST_EXTERN.${_c}+=	--extern ${_RUST_NAME.${_d}}=${_RUST_OUT.${_d}}
.  endfor

# TOOL_RUSTC is an absolute path or found by $PATH; if the former, a new
# compiler compiles everything again.  In what rustc writes for make,
# the target lacks its directory.
${_RUST_OUT.${_c}}: ${_RUST_SRC.${_c}} ${_RUST_IN.${_c}} ${TOOL_RUSTC:M/*}
	${_MKTARGET_COMPILE}
	@mkdir -p ${.TARGET:H}
	${RUST_ENV.${_c}} ${TOOL_RUSTC} --crate-name ${_RUST_NAME.${_c}} \
	    --crate-type ${_RUST_TYPE.${_c}} \
	    --edition ${RUST_EDITION.${_c}:U2024} \
	    ${RUSTFLAGS_COMMON} ${_RUST_FLAGS.${_c}} ${_RUST_REMAP} \
	    -C metadata=${_c} --cap-lints ${RUST_LINTS.${_c}:Uwarn} \
	    ${RUST_FLAGS.${_c}} ${RUSTFLAGS} ${_RUST_EXTERN.${_c}} \
	    ${"${_RUST_TYPE.${_c}}" == "proc-macro":?--extern proc_macro:} \
	    --emit dep-info=${.TARGET}.d.tmp --emit link=${.TARGET} \
	    ${_RUST_SRC.${_c}}
	@${TOOL_SED} -e '/^[^ ]*\.tmp: /d' -e 's,^${.TARGET:T}: ,${.TARGET}: ,' \
	    ${.TARGET}.d.tmp > ${.TARGET}.d && rm -f ${.TARGET}.d.tmp
.endfor

##### Basic targets
realall:	${_RUST_OUTS}

${TARGETS}:	# ensure existence

CLEANFILES+=	${_RUST_OUTS}
CLEANDIRFILES+=	${_RUST_DEPFILES}

# What each crate read, its modules and the files it includes.
.if !make(clean) && !make(cleandir) && !make(obj)
.  for _f in ${_RUST_DEPFILES}
.    dinclude "${.OBJDIR}/${_f}"
.  endfor
.endif

.include <bsd.obj.mk>
.include <bsd.clean.mk>

.endif	# !defined(_BSD_RUST_MK_)
