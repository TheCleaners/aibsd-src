#	$NetBSD: Makefile,v 1.1 2023/08/19 22:56:44 christos Exp $

.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/compat/linux
TESTS_SH=	t_inotify
TESTS_SH+=	t_abi
TESTS_SH+=	t_auxv
TESTS_SH+=	t_copy
TESTS_SH+=	t_emulroot
TESTS_SH+=	t_ioctl
TESTS_SH+=	t_madvise
TESTS_SH+=	t_mmap
TESTS_SH+=	t_netlink
TESTS_SH+=	t_openat2
TESTS_SH+=	t_packet
TESTS_SH+=	t_pcisysfs
TESTS_SH+=	t_process
TESTS_SH+=	t_procfs
TESTS_SH+=	t_sockopt
TESTS_SH+=	t_termios
TESTS_SH+=	t_unixname

TC_PROGS=	h_inotify_init
TC_PROGS+=	h_inotify_directory
TC_PROGS+=	h_inotify_single_file
TC_PROGS+=	h_inotify_watch_change
TC_PROGS+=	h_auxv
TC_PROGS+=	h_copy
TC_PROGS+=	h_emulroot
TC_PROGS+=	h_ioctl
TC_PROGS+=	h_ioctl_fail	# run by ../../modules/t_linux_ioctl
TC_PROGS+=	h_madvise
TC_PROGS+=	h_mmap
TC_PROGS+=	h_netlink
TC_PROGS+=	h_netlink_dump
TC_PROGS+=	h_openat2
TC_PROGS+=	h_pcisysfs
TC_PROGS+=	h_process
TC_PROGS+=	h_procfs
TC_PROGS+=	h_procfs_zombie
TC_PROGS+=	h_sigmissing
TC_PROGS+=	h_sigrange
TC_PROGS+=	h_sockopt
TC_PROGS+=	h_termios
TC_PROGS+=	h_unixname

.PATH: ${.CURDIR}/arch/${MACHINE_ARCH}

# Without start files nothing would apply relocations.
NOPIE=		# defined
LDFLAGS+=	-nostartfiles -static
CFLAGS+=	-I${.CURDIR}/../../../sys
CFLAGS+=	-I${.CURDIR}
CFLAGS+=	-D_STANDALONE

FILESDIR=	${TESTSDIR}

.for _P in ${TESTS_SH}
.if ${MACHINE_ARCH} == "x86_64"
TESTS_SH_SRC_${_P}=	h_common.sh
.else
TESTS_SH_SRC_${_P}=	h_not_supported.sh
.endif
TESTS_SH_SRC_${_P}+=	${_P}.sh
.endfor

.for _P in ${TC_PROGS}
CLEANFILES+=		${_P}
FILES+=			${_P}

.if ${MACHINE_ARCH} == "x86_64"
PROGS+=			${_P}.out
SRCS.${_P}.out=		${_P}.c
SRCS.${_P}.out+=	h_linux.c
SRCS.${_P}.out+=	h_syscall.c
MAN.${_P}.out=		# empty
FILESMODE_${_P}=	${BINMODE}

proginstall-${_P}.out:
	# Do not install

${_P}: ${_P}.out
	${_MKTARGET_CREATE}
	cp ${.ALLSRC} ${.TARGET}
	${ELFEDIT} --output-osabi Linux ${.TARGET}
.else
${_P}:
	echo '' > ${.TARGET}
.endif

realall: ${_P}
.endfor

# h_abi and h_packet need nothing from the system and are built for both of
# the architectures that an x86_64 kernel runs Linux programs of.
H_ABI_FLAGS=	-O1 -ffreestanding -fno-builtin -fno-stack-protector
H_ABI_FLAGS+=	-fno-pie -no-pie -nostdlib -static

.for _P _M _S in h_abi -m64 h_abi.c h_abi32 -m32 h_abi.c \
    h_packet -m64 h_packet.c h_packet32 -m32 h_packet.c
CLEANFILES+=		${_P}
FILES+=			${_P}
FILESMODE_${_P}=	${BINMODE}

.if ${MACHINE_ARCH} == "x86_64"
${_P}: ${_S}
	${_MKTARGET_CREATE}
	${CC} ${_M} ${H_ABI_FLAGS} -o ${.TARGET} ${.ALLSRC}
	${ELFEDIT} --output-osabi Linux ${.TARGET}
.else
${_P}:
	echo '' > ${.TARGET}
.endif

realall: ${_P}
.endfor

CLEANFILES+=	${TESTS_SH}
CLEANFILES+=	Atffile

.include <bsd.test.mk>
