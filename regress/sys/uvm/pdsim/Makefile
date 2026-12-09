# $Id: Makefile,v 1.3 2023/08/24 14:53:02 andvar Exp $

CPROGS=		lirs
HPROGS=		lfu lru nbsd opt rand
HPROGS+=	genpat5
HPROGS+=	renumber
PROGS+=		linux

C_COMPILE=	${CC:Ucc} -O2 -Wall -Werror

# The policies are the kernel's own files, built with PDSIM defined;
# pdsim.h stands in for the kernel, so nothing else of it is needed and
# the simulators build on any host.
SYSSRC?=	${.CURDIR}/../../../../sys
.PATH:		${SYSSRC}/uvm

# The simulators of the kernel's policies, and lirs.  The reference
# policies and trace tools in Haskell (make haskell) need ghc.
all:	_mkall
haskell: ${HPROGS} linux


# clock-pro

CPRO_CFLAGS.useonce=	-DUSEONCE
CPRO_CFLAGS.listq=	-DLISTQ
CPRO_CFLAGS.listq_useonce=	-DLISTQ -DUSEONCE
CPRO_CFLAGS.default=

CPRO_CFLAGS.listq_adaptive=	-DADAPTIVE -DLISTQ
CPRO_CFLAGS.listq_useonce_adaptive=	-DADAPTIVE -DLISTQ -DUSEONCE
CPRO_CFLAGS.useonce_adaptive=	-DADAPTIVE -DUSEONCE
CPRO_CFLAGS.adaptive=	-DADAPTIVE

PDSIM_CPRO_VARIANTS+=	default
PDSIM_CPRO_VARIANTS+=	listq
PDSIM_CPRO_VARIANTS+=	useonce
PDSIM_CPRO_VARIANTS+=	listq_useonce

PDSIM_CPRO_VARIANTS+=	listq_adaptive
PDSIM_CPRO_VARIANTS+=	useonce_adaptive
PDSIM_CPRO_VARIANTS+=	listq_useonce_adaptive
PDSIM_CPRO_VARIANTS+=	adaptive

PDSIM_PROGS+=	${PDSIM_CPRO_VARIANTS:S/^/pdsim.cpro_/}
PDSIM_PROGS.DBG+=	${PDSIM_CPRO_VARIANTS:S/^/pdsim.dbg.cpro_/}
.for _V in ${PDSIM_CPRO_VARIANTS}
pdsim.cpro_${_V}:	pdsim.c pdsim.h uvm_pdpolicy_clockpro.c
	${C_COMPILE} -I${.CURDIR} -DPDSIM ${CPRO_CFLAGS.${_V}} -o ${.TARGET} ${.ALLSRC:M*.c}
pdsim.dbg.cpro_${_V}:	pdsim.c pdsim.h uvm_pdpolicy_clockpro.c
	${C_COMPILE} -I${.CURDIR} -DPDSIM -DDEBUG ${CPRO_CFLAGS.${_V}} -o ${.TARGET} ${.ALLSRC:M*.c}
.endfor


# clock

CLOCK_CFLAGS.default=
CLOCK_CFLAGS.inact90=	-DCLOCK_INACTIVEPCT=90

PDSIM_CLOCK_VARIANTS+=	default
PDSIM_CLOCK_VARIANTS+=	inact90

PDSIM_PROGS+=	${PDSIM_CLOCK_VARIANTS:S/^/pdsim.clock_/}
PDSIM_PROGS.DBG+=	${PDSIM_CLOCK_VARIANTS:S/^/pdsim.dbg.clock_/}
.for _V in ${PDSIM_CLOCK_VARIANTS}
pdsim.clock_${_V}:	pdsim.c pdsim.h uvm_pdpolicy_clock.c
	${C_COMPILE} -I${.CURDIR} -DPDSIM ${CLOCK_CFLAGS.${_V}} -o ${.TARGET} ${.ALLSRC:M*.c}
pdsim.dbg.clock_${_V}:	pdsim.c pdsim.h uvm_pdpolicy_clock.c
	${C_COMPILE} -I${.CURDIR} -DPDSIM -DDEBUG ${CLOCK_CFLAGS.${_V}} -o ${.TARGET} ${.ALLSRC:M*.c}
.endfor


PDSIM_ALL=	${PDSIM_PROGS} ${PDSIM_PROGS.DBG}
PROGS+=		${PDSIM_ALL}

ALLPROGS=	${PROGS} ${CPROGS} ${HPROGS} ${TESTPROGS}
_mkall:	${PDSIM_ALL} ${CPROGS}
.SUFFIXES:	.hs

clean:
	rm -rf ${ALLPROGS}
	rm -rf ${HPROGS:S/$/.hi/g}
	rm -rf ${HPROGS:S/$/.o/g}

.hs:
	rm -rf ${.IMPSRC:S/.hs/.o/g}
	ghc -cpp -O -o ${.TARGET} --make ${.TARGET}

linux:	nbsd.hs
	rm -rf ${.ALLSRC:S/.hs/.o/g}
	ghc -cpp -O -DLINUX -o ${.TARGET} --make nbsd
