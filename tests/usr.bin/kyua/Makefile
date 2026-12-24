# Copyright (c) 2026 The aiBSD contributors
# SPDX-License-Identifier: BSD-2-Clause

# kyua(1)'s own tests of its timers, which end the tests that take too long,
# and a test of the factor for slow machines.

NOMAN=		# defined

.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/usr.bin/kyua
KYUADIR=	${NETBSDSRCDIR}/external/bsd/kyua
KYUADIST=	${KYUADIR}/dist

TESTS_CXX=	t_timer
TESTS_SH=	t_timeout_factor

SRCS.t_timer=	timer_test.cpp
.for f in \
	utils/datetime utils/env utils/passwd utils/sanity utils/stream \
	utils/units \
	utils/format/exceptions utils/format/formatter \
	utils/fs/directory utils/fs/exceptions utils/fs/operations \
	utils/fs/path \
	utils/logging/operations \
	utils/process/exceptions utils/process/operations \
	utils/process/status utils/process/system \
	utils/signals/exceptions utils/signals/interrupts utils/signals/misc \
	utils/signals/programmer utils/signals/timer \
	utils/text/exceptions utils/text/operations utils/text/templates
# Some directories have files of the same name.
SRCS.t_timer+=	${f:S,/,_,g}.cpp
BUILDSYMLINKS+=	${KYUADIST}/${f}.cpp ${f:S,/,_,g}.cpp
COPTS.${f:S,/,_,g}.cpp+=	-Wno-old-style-cast
.endfor
COPTS.timer_test.cpp+=	-Wno-old-style-cast

.PATH:	${KYUADIST}/utils/signals

# utils/defs.hpp is generated from its template, as configure would.
DPSRCS+=	utils/defs.hpp
CLEANFILES+=	utils/defs.hpp
utils/defs.hpp: ${KYUADIST}/utils/defs.hpp.in
	${_MKTARGET_CREATE}
	mkdir -p utils
	${TOOL_SED} -e 's,@ATTRIBUTE_PURE@,__attribute__((__pure__)),g' \
	    ${.ALLSRC} > ${.TARGET}.tmp && mv ${.TARGET}.tmp ${.TARGET}

CXXFLAGS+=	-std=gnu++20
CPPFLAGS+=	-I${.OBJDIR} -I${KYUADIR} -I${KYUADIST} -DHAVE_CONFIG_H
WARNS=		3

.include <bsd.test.mk>
