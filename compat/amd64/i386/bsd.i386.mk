#	$NetBSD: bsd.i386.mk,v 1.7 2016/10/22 20:33:51 christos Exp $

LD+=			-m elf_i386
MLIBDIR=		i386
LIBGCC_MACHINE_ARCH=	${MLIBDIR}
LIBC_MACHINE_ARCH=	${MLIBDIR}
COMMON_MACHINE_ARCH=	${MLIBDIR}
KVM_MACHINE_ARCH=	${MLIBDIR}
PTHREAD_MACHINE_ARCH=	${MLIBDIR}
BFD_MACHINE_ARCH=	${MLIBDIR}
CSU_MACHINE_ARCH=	${MLIBDIR}
CRYPTO_MACHINE_CPU=	${MLIBDIR}
LDELFSO_MACHINE_CPU=	${MLIBDIR}
GOMP_MACHINE_ARCH=	${MLIBDIR}
XORG_MACHINE_ARCH=	${MLIBDIR}
LLVM_MACHINE_ARCH=	${MLIBDIR}

# The 32-bit libraries run on amd64 processors only: the x86-64
# baseline (cmpxchg8b, cmov, SSE2), which GCC's -m32 already assumes
# here, for clang too, whose -m32 would target NetBSD/i386's 486 (its
# 64-bit atomics then calls into libc).  Floating point in SSE2, as
# the 64-bit libraries do it, for both compilers: each operation
# rounded to its type, not kept in the x87's 80 bits until a spill.
# Values still return in %st(0), the i386 ABI's way.  What is built
# without SSE (-mno-sse, as ld.elf_so is) empties COMPAT_FPMATH, or
# GCC refuses the SSE arithmetic.  The i386 stack is aligned to 4 bytes
# only (ld.elf_so's entry, signal delivery, new threads and makecontext
# keep no more).  clang assumes that on NetBSD/i386 and realigns a
# function that keeps SSE values on the stack; GCC assumes 16 and does
# not, unless told to (-mstackrealign, where needed only; Mesa's 32-bit
# SSE2 code uses it too).  Both accept the option: it may reach clang++
# (COPTS are C++'s too), which then realigns every function.
COMPAT_FPMATH?=		-mfpmath=sse
.ifndef _COMPAT_AMD64_I386_MARCH_
_COMPAT_AMD64_I386_MARCH_=1
COPTS+=			-march=x86-64 ${COMPAT_FPMATH} \
			${ACTIVE_CC:Mgcc:C/.+/-mstackrealign/}
CPUFLAGS+=		-march=x86-64
.endif

.include "${.PARSEDIR}/../../m32.mk"
