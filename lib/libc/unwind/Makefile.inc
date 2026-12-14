# libc's unwinder, without libgcc_eh (HAVE_LLVM_UNWIND): LLVM's
# libunwind, from the architecture's source list, which
# tools/import/vendor cmake writes from upstream's CMake build
# (external/apache2/llvm/import.conf, [cmake.unwind-<arch>]).
#
# Left out: the unwinders of other targets (ARM EHABI, Windows SEH,
# setjmp/longjmp unwinding, WebAssembly).  The interfaces upstream
# exports (_Unwind_*, unw_*, __register_frame*) are libc's, and the
# dynamic registration functions __unw_*_dynamic_*; the rest
# is hidden.

UNWIND_SRCDIR=	${NETBSDSRCDIR}/external/apache2/llvm/dist
.include "${NETBSDSRCDIR}/external/apache2/llvm/libunwind/${LIBC_MACHINE_ARCH}.mk"

LIBC_UNWIND_NOT=	Unwind-EHABI.cpp Unwind-seh.cpp Unwind-sjlj.c \
			Unwind-wasm.c

.for suf in .S .c .cpp
.PATH${suf}:	${UNWIND_PATH${suf}}
.endfor
.PATH:		${UNWIND_SRCDIR}/libunwind/include

.for src in ${UNWIND_SRCS:${LIBC_UNWIND_NOT:@p@N${p}@:ts:}}
SRCS+=		${src}
CPPFLAGS.${src}+=	${UNWIND_${UNWIND_SET.${src}}_CPPFLAGS} \
			${UNWIND_CPPFLAGS.${src}}
# Upstream's flags without its warning choices, but with its
# -Wno-error: libc's warnings stay warnings on upstream's code.
COPTS.${src}+=	${UNWIND_${UNWIND_SET.${src}}_COPTS:N-W*:N-pedantic} \
		${UNWIND_COPTS.${src}} -fvisibility=hidden -Wno-error
.  if ${UNWIND_SET.${src}} != "CXX"
COPTS.${src}:=	${COPTS.${src}:N-fno-rtti:N-nostdinc++}
.  endif
.endfor

# The dynamic unwind-table registration functions, exported as
# upstream's shared libunwind exports them, __register_frame taking a
# whole .eh_frame section as well as one FDE (see unwind_exports.h).
CPPFLAGS.libunwind.cpp+=	-include ${NETBSDSRCDIR}/lib/libc/unwind/unwind_exports.h
.PATH.c:	${NETBSDSRCDIR}/lib/libc/unwind
SRCS+=		unwind_register.c

INCS+=		__libunwind_config.h libunwind.h unwind.h \
		unwind_arm_ehabi.h unwind_itanium.h
