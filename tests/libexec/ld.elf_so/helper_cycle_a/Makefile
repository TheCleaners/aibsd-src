LIB=		h_helper_cycle_a
SRCS=		h_helper_cycle_a.c

# This library and helper_cycle_b need each other.  Whichever is linked
# first needs something in the place of the other: a library of the same
# name that is not installed.
CYCLEB=		libcycle_b_stub.so
CLEANFILES+=	${CYCLEB}
${CYCLEB}: cycle_b_stub.c
	${_MKTARGET_CREATE}
	${CC} ${CFLAGS} ${CPPFLAGS} -fPIC -shared -nostdlib \
	    -Wl,-soname,libh_helper_cycle_b.so.1 -o ${.TARGET} \
	    ${.CURDIR}/cycle_b_stub.c

DPADD+=		${CYCLEB}
LDADD+=		-Wl,-rpath,${TESTSDIR} -L. -lcycle_b_stub

.include "../helper.mk"
