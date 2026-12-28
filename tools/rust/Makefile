#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#
# The Rust compiler for the build host and the standard libraries of the
# host and the target, as ${TOOLDIR}/rust, from the Rust project's
# archives (versions.mk).  They come from the directory RUSTDISTDIR if
# that is set, and are downloaded otherwise; either way only an archive
# with the recorded checksum is used.  For a target the project makes no
# library for, it is compiled from its sources.  With RUSTC set to a compiler of
# the builder's own, there is nothing to install, only to check.

.include <bsd.hostinit.mk>
.include "${.PARSEDIR}/versions.mk"

.if defined(RUSTC)

realall: check-rustc
check-rustc: .PHONY
	@d=$$(${RUSTC} --print target-libdir --target ${RUST_TARGET}) && \
	    ls $$d/libstd-*.rlib >/dev/null 2>&1 || { \
		echo "*** RUSTC=${RUSTC} does not run, or has no standard" \
		    "library for ${RUST_TARGET}." >&2; exit 1; }

.else

_UNAME!=	uname -s -m
_HOST:=		${RUST_HOST.${_UNAME:ts-}}

.  if empty(_HOST)
_ERR=		No Rust compiler is recorded for a ${_UNAME} build host \
		(tools/rust/versions.mk)
.  elif empty(RUST_SHA256.rust-std.${RUST_TARGET}) && \
    empty(RUST_STD_BUILD:M${RUST_TARGET})
_ERR=		The Rust project has no standard library for ${RUST_TARGET}
.  endif

.  if defined(_ERR)
realall: .PHONY
	@echo "*** ${_ERR:M*}." >&2; \
	echo "*** Set RUSTC to a compiler that has one, or MKRUST=no." >&2; \
	exit 1
.  else

RUSTDIR=	${TOOLDIR}/rust
_DISTDIR=	${RUSTDISTDIR:U${.OBJDIR}}
# The compiler is first: a new one replaces all that is there.
_PARTS=		rustc.${_HOST}
.    for _t in ${_HOST} ${RUST_TARGET}
.      if empty(RUST_SHA256.rust-std.${_t})
_PARTS+=	rust-src
.      elif empty(_PARTS:Mrust-std.${_t})
_PARTS+=	rust-std.${_t}
.      endif
.    endfor

.    for _p in ${_PARTS}
_NAME.${_p}:=	${_p:R}-${RUST_VERSION}${_p:M*.*:C/^[^.]*\./-/}
_FILE.${_p}:=	${_DISTDIR}/${_NAME.${_p}}.tar.xz
.      if ${_p} == "rust-src"
_STAMP.${_p}:=	${RUSTDIR}/.rust-std-${RUST_VERSION}-${RUST_TARGET}
.      else
_STAMP.${_p}:=	${RUSTDIR}/.${_NAME.${_p}}
.      endif

.      if defined(RUSTDISTDIR)
.        if !exists(${_FILE.${_p}})
${_FILE.${_p}}: .PHONY
	@echo "*** RUSTDISTDIR has no ${.TARGET:T}" \
	    "(${RUST_URL}/${.TARGET:T})." >&2; exit 1
.        endif
.      else
${_FILE.${_p}}:
	${_MKTARGET_CREATE}
	@url=${RUST_URL}/${.TARGET:T}; \
	if command -v curl >/dev/null 2>&1; then \
		set -- curl -fsSL -o; \
	elif command -v wget >/dev/null 2>&1; then \
		set -- wget -q -O; \
	else \
		set -- ftp -V -o; \
	fi; \
	"$$@" ${.TARGET}.part $$url || { \
		echo "*** Cannot download $$url." >&2; \
		echo "*** Without a network, put it into a directory and set" \
		    "RUSTDISTDIR to that." >&2; exit 1; }; \
	mv ${.TARGET}.part ${.TARGET}
CLEANDIRFILES+=	${_FILE.${_p}:T} ${_FILE.${_p}:T}.part
.      endif

_CHECK.${_p}= \
	sum=$$(${TOOL_CKSUM} -a sha256 < ${_FILE.${_p}}); \
	[ "$$sum" = "${RUST_SHA256.${_p}}" ] || { \
		echo "*** ${_FILE.${_p}} has the SHA-256 $$sum," \
		    "not ${RUST_SHA256.${_p}}." >&2; exit 1; }
${_NAME.${_p}}.ok: ${_FILE.${_p}} ${.PARSEDIR}/versions.mk
	${_MKTARGET_CREATE}
	@${_CHECK.${_p}}
	touch ${.TARGET}
CLEANDIRFILES+=	${_NAME.${_p}}.ok

realall: ${_NAME.${_p}}.ok
realinstall: ${_STAMP.${_p}}

.      if ${_p} == "rust-src"
# The target's library, compiled with the compiler just installed.
${_STAMP.${_p}}: ${_NAME.${_p}}.ok ${_STAMP.rust-std.${_HOST}} mkstd.sh
	${_MKTARGET_INSTALL}
	@${_CHECK.${_p}}
	rm -rf ${_NAME.${_p}}
	${TOOL_XZ} -dc ${_FILE.${_p}} | ${TOOL_PAX} --gnu -r \
	    -s ',^\([^/]*\)/rust-src/lib/rustlib/src/rust/library/,\1/,' \
	    -s ',.*,,'
	${HOST_SH} ${.CURDIR}/mkstd.sh ${RUSTDIR} \
	    ${.OBJDIR}/${_NAME.${_p}} ${RUST_TARGET} ${RUST_VERSION}
	rm -rf ${_NAME.${_p}}
	touch ${.TARGET}
.      else
# Only what compiles: no manual pages, rustdoc or debugger scripts.
${_STAMP.${_p}}: ${_NAME.${_p}}.ok
	${_MKTARGET_INSTALL}
	@${_CHECK.${_p}}
.      if ${_p:R} == "rustc"
	rm -rf ${RUSTDIR}
	mkdir -p ${RUSTDIR}
.      endif
	cd ${RUSTDIR} && ${TOOL_XZ} -dc ${_FILE.${_p}} | ${TOOL_PAX} --gnu -r \
	    -s ',^[^/]*/[^/]*/bin/rustc$$,bin/rustc,' \
	    -s ',^[^/]*/[^/]*/lib/,lib/,' \
	    -s ',.*,,'
.      if ${_p:R} == "rustc"
	touch ${RUSTDIR}/bin/rustc
	${RUSTDIR}/bin/rustc --version
.      endif
	touch ${.TARGET}
.      endif
.    endfor

.    for _p in ${_PARTS:[2..-1]}
${_STAMP.${_p}}: ${_STAMP.${_PARTS:[1]}}
.    endfor

.  endif
.endif

.include <bsd.obj.mk>
.include <bsd.clean.mk>
.include <bsd.subdir.mk>
