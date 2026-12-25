LIB=		h_helper_cycle_user
SRCS=		h_helper_cycle_user.c

CYCLEADIR_cmd=	cd ${.CURDIR}/../helper_cycle_a && ${PRINTOBJDIR}
CYCLEADIR=	${CYCLEADIR_cmd:sh}
CYCLEBDIR_cmd=	cd ${.CURDIR}/../helper_cycle_b && ${PRINTOBJDIR}
CYCLEBDIR=	${CYCLEBDIR_cmd:sh}
LDADD+=		-Wl,-rpath,${TESTSDIR} -L${CYCLEADIR} -lh_helper_cycle_a \
		-L${CYCLEBDIR} -lh_helper_cycle_b

.include "../helper.mk"
