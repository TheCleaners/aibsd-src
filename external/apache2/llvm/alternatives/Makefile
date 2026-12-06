#	$NetBSD$
#
# Base's LLVM as the llvm-23 provider of the llvm group of
# alternatives(8): /usr/bin/<program> links to /etc/alternatives/<program>,
# which links to /usr/lib/llvm-23/bin/<program>.  The build installs the
# links of this, the default provider; alternatives(8) moves them when
# another provider is chosen.

.include <bsd.own.mk>

LLVM_PREFIX=	/usr/lib/llvm-23

PROGRAMS!=	${TOOL_SED} -e '/^\#/d' ${.CURDIR}/programs.llvmrt
.if ${MKLLVM} != "no"
PROGRAMS+=	${:!${TOOL_SED} -e '/^\#/d' ${.CURDIR}/programs.llvm!}
.endif

.for p in ${PROGRAMS}
SYMLINKS+=	/etc/alternatives/${p} /usr/bin/${p}
SYMLINKS+=	${LLVM_PREFIX}/bin/${p} /etc/alternatives/${p}
.endfor

FILES=		llvm-23
FILESDIR=	/usr/share/alternatives/llvm
FILESBUILD=	yes
CLEANFILES+=	llvm-23

# Made every time, as its links depend on MKLLVM; replaced only when
# they change.
llvm-23: .PHONY
	${_MKTARGET_CREATE}
	(echo '# Base LLVM 23, installed with the system.'; \
	 echo 'group llvm'; echo 'provider llvm-23'; echo 'priority 23'; \
	 for p in ${PROGRAMS}; do \
		echo "link /usr/bin/$$p ${LLVM_PREFIX}/bin/$$p"; \
	 done) >${.TARGET}.tmp && \
	if cmp -s ${.TARGET}.tmp ${.TARGET}; then \
		rm -f ${.TARGET}.tmp; \
	else \
		${MV} ${.TARGET}.tmp ${.TARGET}; \
	fi

# No program: the standard targets (includes, all, install), files
# and links.
.include <bsd.prog.mk>
