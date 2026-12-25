LIB=		h_helper_cycle_b
SRCS=		h_helper_cycle_b.c

CYCLEADIR_cmd=	cd ${.CURDIR}/../helper_cycle_a && ${PRINTOBJDIR}
CYCLEADIR=	${CYCLEADIR_cmd:sh}
LDADD+=		-Wl,-rpath,${TESTSDIR} -L${CYCLEADIR} -lh_helper_cycle_a \
		-Wl,--allow-shlib-undefined

.include "../helper.mk"
