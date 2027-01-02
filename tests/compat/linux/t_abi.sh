#
# Copyright (c) 2027 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

# What a Linux program sees and passes is in Linux's terms: h_abi has a
# section for each subject, as an x86_64 and as an i386 program.

ensure_emul32_exists()
{
	modstat | grep -q '^compat_linux32\W' ||
		atf_skip "32-bit Linux emulation not loaded"
}

# One test case for h_abi and one for h_abi32.
section()
{
	local name="$1" descr="$2" bits

	SECTIONS="${SECTIONS} ${name}"
	for bits in "" 32; do
		atf_test_case "${name}${bits}"
		eval "${name}${bits}_head() {
			atf_set descr '${descr}${bits:+ (32-bit program)}'
		}"
		eval "${name}${bits}_body() {
			run_section ${name} '${bits}'
		}"
	done
}

run_section()
{
	local prog="$(atf_get_srcdir)/h_abi$2" status

	h_ensure_emul_exists
	[ -z "$2" ] || ensure_emul32_exists
	if [ "$1" = pdeathsig ] && [ "$(id -u)" = 0 ]; then
		atf_check cp "${prog}" h_abi.setid
		atf_check chown nobody h_abi.setid
		atf_check chmod 4755 h_abi.setid
		atf_check chmod 755 .
	fi
	"${prog}" "$1"
	status=$?
	[ ${status} -ne 2 ] || atf_skip "not implemented"
	[ ${status} -eq 0 ] || atf_fail "h_abi$2 $1 failed: ${status}"
}

section siginfo "What siginfo says of the sender of a signal"
section timers "POSIX timers and timer descriptors"
section sigevent "Timer signals to a thread, their overruns and clocks"
section wait "Stopped and continued children, and their resource usage"
section msgflags "Message flags of send and recv"
section accept4 "accept4"
section soerror "The error number that SO_ERROR holds"
section socktimeo "Socket timeouts"
section sockbuf "Socket buffer sizes beyond what is allowed"
section multicast "Sizes of the multicast socket options"
section keepalive "Units of the TCP keepalive times"
section ifflags "Interface flags, addresses and errors"
section statfs "The size of struct statfs"
section termios "Terminal speeds and disabled control characters"
section badflags "Flag words with unknown bits"
section rlimit "Resource limits that the system does not have"
section epoll "Event bits of epoll"
section tee "Copying from one pipe to another"
section emptypath "The *at calls with an empty path"
section devnum "Numbers of the standard devices"
section ctty "Which open gives a session its controlling terminal"
section pdeathsig "The signal sent when the parent is gone"
section killall "kill(-1) when nobody may be signalled"

atf_init_test_cases()
{
	local s

	for s in ${SECTIONS}; do
		atf_add_test_case "${s}"
		atf_add_test_case "${s}32"
	done
}
