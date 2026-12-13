.include <bsd.init.mk>

.PATH:		${SRCDIR}

PROG_CXX=	kyua
BINDIR=		/usr/bin

# Kyua's internal libraries are compiled into the program, as FreeBSD
# does; nothing else links them.
SRCS=	\
	cli/cmd_about.cpp \
	cli/cmd_config.cpp \
	cli/cmd_db_exec.cpp \
	cli/cmd_db_migrate.cpp \
	cli/cmd_debug.cpp \
	cli/cmd_help.cpp \
	cli/cmd_list.cpp \
	cli/cmd_report.cpp \
	cli/cmd_report_html.cpp \
	cli/cmd_report_junit.cpp \
	cli/cmd_test.cpp \
	cli/common.cpp \
	cli/config.cpp \
	cli/main.cpp \
	drivers/debug_test.cpp \
	drivers/list_tests.cpp \
	drivers/report_junit.cpp \
	drivers/run_tests.cpp \
	drivers/scan_results.cpp \
	engine/atf.cpp \
	engine/atf_list.cpp \
	engine/atf_result.cpp \
	engine/config.cpp \
	engine/exceptions.cpp \
	engine/execenv/execenv.cpp \
	engine/execenv/execenv_host.cpp \
	engine/filters.cpp \
	engine/googletest.cpp \
	engine/googletest_list.cpp \
	engine/googletest_result.cpp \
	engine/kyuafile.cpp \
	engine/plain.cpp \
	engine/requirements.cpp \
	engine/scanner.cpp \
	engine/scheduler.cpp \
	engine/tap.cpp \
	engine/tap_parser.cpp \
	main.cpp \
	model/context.cpp \
	model/exceptions.cpp \
	model/metadata.cpp \
	model/test_case.cpp \
	model/test_program.cpp \
	model/test_result.cpp \
	os/freebsd/execenv_jail_manager.cpp \
	os/freebsd/execenv_jail_stub.cpp \
	os/freebsd/main.cpp \
	store/dbtypes.cpp \
	store/exceptions.cpp \
	store/layout.cpp \
	store/metadata.cpp \
	store/migrate.cpp \
	store/read_backend.cpp \
	store/read_transaction.cpp \
	store/write_backend.cpp \
	store/write_transaction.cpp \
	utils/cmdline/base_command.cpp \
	utils/cmdline/exceptions.cpp \
	utils/cmdline/globals.cpp \
	utils/cmdline/options.cpp \
	utils/cmdline/parser.cpp \
	utils/cmdline/ui.cpp \
	utils/cmdline/ui_mock.cpp \
	utils/config/exceptions.cpp \
	utils/config/keys.cpp \
	utils/config/lua_module.cpp \
	utils/config/nodes.cpp \
	utils/config/parser.cpp \
	utils/config/tree.cpp \
	utils/datetime.cpp \
	utils/env.cpp \
	utils/format/exceptions.cpp \
	utils/format/formatter.cpp \
	utils/fs/auto_cleaners.cpp \
	utils/fs/directory.cpp \
	utils/fs/exceptions.cpp \
	utils/fs/lua_module.cpp \
	utils/fs/operations.cpp \
	utils/fs/path.cpp \
	utils/logging/operations.cpp \
	utils/memory.cpp \
	utils/passwd.cpp \
	utils/process/child.cpp \
	utils/process/deadline_killer.cpp \
	utils/process/exceptions.cpp \
	utils/process/executor.cpp \
	utils/process/fdstream.cpp \
	utils/process/isolation.cpp \
	utils/process/operations.cpp \
	utils/process/status.cpp \
	utils/process/system.cpp \
	utils/process/systembuf.cpp \
	utils/sanity.cpp \
	utils/signals/exceptions.cpp \
	utils/signals/interrupts.cpp \
	utils/signals/misc.cpp \
	utils/signals/programmer.cpp \
	utils/signals/timer.cpp \
	utils/sqlite/c_gate.cpp \
	utils/sqlite/database.cpp \
	utils/sqlite/exceptions.cpp \
	utils/sqlite/statement.cpp \
	utils/sqlite/transaction.cpp \
	utils/stacktrace.cpp \
	utils/stream.cpp \
	utils/text/exceptions.cpp \
	utils/text/operations.cpp \
	utils/text/regex.cpp \
	utils/text/table.cpp \
	utils/text/templates.cpp \
	utils/units.cpp

# utils/defs.hpp is generated from its template, as configure would.
DPSRCS+=	utils/defs.hpp
CLEANFILES+=	utils/defs.hpp
utils/defs.hpp: ${SRCDIR}/utils/defs.hpp.in
	${_MKTARGET_CREATE}
	mkdir -p utils
	${TOOL_SED} -e 's,@ATTRIBUTE_PURE@,__attribute__((__pure__)),g' \
	    ${.ALLSRC} > ${.TARGET}.tmp && mv ${.TARGET}.tmp ${.TARGET}

CXXFLAGS+=	-std=gnu++20
CPPFLAGS+=	-I${.OBJDIR} -I${TOPDIR} -I${SRCDIR}
CPPFLAGS+=	-DHAVE_CONFIG_H
CPPFLAGS+=	-DGDB=\"/usr/bin/gdb\"
CPPFLAGS+=	-DKYUA_ARCHITECTURE=\"${MACHINE_ARCH}\"
CPPFLAGS+=	-DKYUA_PLATFORM=\"${MACHINE}\"
CPPFLAGS+=	-DKYUA_CONFDIR=\"${KYUA_CONFDIR}\"
CPPFLAGS+=	-DKYUA_DOCDIR=\"${KYUA_DOCDIR}\"
CPPFLAGS+=	-DKYUA_EXAMPLESDIR=\"${KYUA_EGDIR}\"
CPPFLAGS+=	-DKYUA_MISCDIR=\"${KYUA_MISCDIR}\"
CPPFLAGS+=	-DKYUA_STOREDIR=\"${KYUA_STOREDIR}\"

LDADD+=		-llutok -llua -lsqlite3 -lutil -lm
DPADD+=		${LIBLUTOK} ${LIBLUA} ${LIBSQLITE3} ${LIBUTIL} ${LIBM}

WARNS?=		3

# UTILS_UNCONST in utils/defs.hpp casts the C way.
.for f in fs/operations process/deadline_killer process/exceptions \
	process/executor process/operations signals/interrupts \
	signals/misc signals/programmer
COPTS.${f:T}.cpp+=	-Wno-old-style-cast
.endfor

# Manual pages: doc/manbuild.sh expands the __include__ fragments and the
# __VAR__ placeholders.
.PATH:		${SRCDIR}/doc
MANBUILD_DEPS=	${SRCDIR}/doc/manbuild.sh ${SRCDIR}/doc/*.mdoc
.for name in \
	kyua-about.1 kyua-config.1 kyua-db-exec.1 kyua-db-migrate.1 \
	kyua-debug.1 kyua-help.1 kyua-list.1 kyua-report-html.1 \
	kyua-report-junit.1 kyua-report.1 kyua-test.1 kyua.1 \
	kyua.conf.5 kyuafile.5
MAN+=		${name}
CLEANFILES+=	${name}
${name}: ${name}.in ${MANBUILD_DEPS}
	${_MKTARGET_CREATE}
	${HOST_SH} ${SRCDIR}/doc/manbuild.sh \
	    -v "CONFDIR=${KYUA_CONFDIR}" \
	    -v "DOCDIR=${KYUA_DOCDIR}" \
	    -v "EGDIR=${KYUA_EGDIR}" \
	    -v "MISCDIR=${KYUA_MISCDIR}" \
	    -v "PACKAGE=kyua" \
	    -v "STOREDIR=${KYUA_STOREDIR}" \
	    -v "TESTSDIR=${KYUA_TESTSDIR}" \
	    -v "VERSION=${KYUA_VERSION}" \
	    ${.ALLSRC:M*.in} ${.TARGET}
.endfor

.include <bsd.prog.mk>
