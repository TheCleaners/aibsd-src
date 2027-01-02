#
# Copyright (c) 2027 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

# Linux packet sockets, as libpcap and programs like it use them.  h_packet
# has a section for each subject, as an x86_64 and as an i386 program; the
# other end of the wire is the device of a tap(4) interface.

TAP=tap90
TAP2=tap91

ensure_emul32_exists()
{
	modstat | grep -q '^compat_linux32\W' ||
	    atf_skip "32-bit Linux emulation not loaded"
}

prog()
{
	echo "$(atf_get_srcdir)/h_packet$1"
}

setup_emul()
{
	h_ensure_emul_exists
	[ -z "$1" ] || ensure_emul32_exists
}

# An interface and, in the file peerN, the device of its other end.
make_tap()
{
	local tap="$1" unit="${1#tap}"

	! ifconfig "${tap}" >/dev/null 2>&1 || atf_skip "${tap} exists"
	touch "${tap}.made"
	atf_check mknod -m 600 "peer${unit}" c "$(stat -f %Hr /dev/tap0)" \
	    "${unit}"
	atf_check ifconfig "${tap}" create
	atf_check ifconfig "${tap}" up
}

drop_taps()
{
	local f

	for f in *.made; do
		[ -e "${f}" ] || continue
		ifconfig "${f%.made}" destroy >/dev/null 2>&1
	done
	return 0
}

# Wait for the helper to have said "ready" this often.
wait_ready()
{
	local i=0

	while [ "$(grep -c ready out 2>/dev/null)" -lt "$1" ]; do
		i=$((i + 1))
		[ ${i} -lt 100 ] || { cat out; atf_fail "not ready"; }
		sleep 0.1
	done
}

finish_helper()
{
	local status

	wait "$1"
	status=$?
	sed '/^ready$/d' out
	[ ${status} -eq 0 ] || atf_fail "h_packet failed: ${status}"
}

# A test case for h_packet and one for h_packet32.  user is who it must be
# run by, body the function that runs it.
section()
{
	local name="$1" user="$2" body="$3" descr="$4" bits

	SECTIONS="${SECTIONS} ${name}"
	for bits in "" 32; do
		atf_test_case "${name}${bits}" cleanup
		eval "${name}${bits}_head() {
			atf_set descr '${descr}${bits:+ (32-bit program)}'
			atf_set require.user '${user}'
			[ ${body} = plain ] || atf_set require.kmods if_tap
		}"
		eval "${name}${bits}_body() {
			setup_emul '${bits}'
			body_${body} ${name} '${bits}'
		}"
		eval "${name}${bits}_cleanup() {
			drop_taps
		}"
	done
}

# No interface is needed.
body_plain()
{
	atf_check "$(prog $2)" "$1"
}

body_tap()
{
	make_tap "${TAP}"
	atf_check "$(prog $2)" "$1" "${TAP}" "$(pwd)/peer90"
}

body_rawip()
{
	make_tap "${TAP}"
	atf_check ifconfig "${TAP}" inet 192.0.2.1/24
	atf_check -o ignore arp -s 192.0.2.2 02:00:00:00:00:02
	atf_check "$(prog $2)" "$1" "${TAP}" "$(pwd)/peer90"
}

body_down()
{
	make_tap "${TAP}"
	atf_check ifconfig "${TAP}" down
	atf_check "$(prog $2)" "$1" "${TAP}"
}

body_members()
{
	make_tap "${TAP}"
	atf_check "$(prog $2)" "$1" "${TAP}"
	atf_check -s exit:1 -o empty sh -c \
	    "ifconfig ${TAP} | grep -E 'PROMISC|ALLMULTI'"
}

body_anynew()
{
	mkfifo in
	"$(prog $2)" "$1" "${TAP}" "$(pwd)/peer90" <in >out 2>&1 &
	local pid=$!
	exec 3>in
	wait_ready 1
	make_tap "${TAP}"
	echo >&3
	exec 3>&-
	finish_helper ${pid}
}

body_holdpromisc()
{
	make_tap "${TAP}"
	mkfifo in
	"$(prog $2)" "$1" "${TAP}" <in >out 2>&1 &
	local pid=$!
	exec 3>in
	wait_ready 1
	atf_check -o match:PROMISC ifconfig "${TAP}"
	echo >&3
	wait_ready 2
	atf_check -o match:PROMISC ifconfig "${TAP}"
	echo >&3
	wait_ready 3
	atf_check -o not-match:PROMISC ifconfig "${TAP}"
	echo >&3
	exec 3>&-
	finish_helper ${pid}
}

body_remove()
{
	make_tap "${TAP}"
	mkfifo in
	"$(prog $2)" "$1" "${TAP}" <in >out 2>&1 &
	local pid=$!
	exec 3>in
	wait_ready 1
	echo >&3
	exec 3>&-
	sleep 0.3
	atf_check ifconfig "${TAP}" destroy
	rm "${TAP}.made"
	finish_helper ${pid}
}

body_churn()
{
	local pid i

	ping -q -i 0.01 -c 1000000 127.0.0.1 >/dev/null 2>&1 &
	echo $! >pinger
	"$(prog $2)" "$1" "${TAP2}" >out 2>&1 &
	pid=$!
	touch "${TAP2}.made"
	i=0
	while kill -0 ${pid} 2>/dev/null; do
		ifconfig "${TAP2}" create || atf_fail "create"
		ifconfig "${TAP2}" inet 10.91.255.1/24 up
		ping -q -i 0.01 -c 3 -w 1 10.91.255.255 >/dev/null 2>&1
		ifconfig "${TAP2}" destroy || atf_fail "destroy"
		i=$((i + 1))
	done
	kill "$(cat pinger)"
	finish_helper ${pid}
	echo "the interface came and went ${i} times"
}

section socket root plain "Creating packet sockets"
section unpriv unprivileged plain "Packet sockets need privilege"
section bind root tap "Binding by interface index, and names"
section loopback root plain "Both directions on the loopback interface"
section rawip root rawip "Raw IP sockets with headers of the program"
section capture root tap "Both directions on an interface"
section protocol root tap "Delivery by protocol"
section filter root tap "Filters and the snapshot length"
section message root tap "recvmsg(), auxiliary data and timestamps"
section stats root tap "Losses and their counting"
section poll root tap "poll(), select(), epoll and blocking"
section ring1 root tap "The first version of the receive ring"
section ring2 root tap "TPACKET_V2 rings"
section ring3 root tap "TPACKET_V3 rings"
section cooked root tap "Rings of cooked sockets, and reserved room"
section limits root tap "Ring requests that are refused"
section quota root plain "Rings are bounded"
section send root tap "Sending"
section senderr root tap "What cannot be sent"
section down root down "An interface that is down"
section any root tap "Capturing on every interface"
section anynew root anynew "Interfaces that appear later are captured too"
section members root members "Memberships of an interface"
section holdpromisc root holdpromisc "Promiscuous mode lasts as long as asked"
section remove root remove "An interface removed under a mapped ring"
section holdmap root plain "A ring mapped after its socket is closed"
section churn root churn "Sockets, rings and interfaces coming and going"

module_source()
{
	modstat | awk -v m="$1" '$1 == m { print $3 }'
}

atf_test_case unload cleanup
unload_head()
{
	atf_set "descr" "The module stays while a packet socket is open," \
	    "even one that a native program holds"
	atf_set "require.user" "root"
	atf_set "timeout" "600"
}
unload_body()
{
	h_ensure_emul_exists
	[ "$(module_source compat_linux)" != builtin ] ||
	    atf_skip "compat_linux is part of the kernel"
	if [ -n "$(module_source compat_linux32)" ]; then
		modunload compat_linux32 ||
		    atf_skip "compat_linux32 is in use"
		touch had32
	fi

	# The socket, with a ring, outlives the Linux program that made it.
	"$(prog)" exec /rescue/sh -c \
	    'echo $$ >holder; exec /rescue/sleep 600' &
	for i in $(seq 100); do
		[ -s holder ] && break
		sleep 0.1
	done
	atf_check test -s holder
	atf_check -s exit:1 -e match:"busy" modunload compat_linux
	# Still there, and working, with frames going into the ring.
	atf_check -o ignore ping -q -c 2 127.0.0.1
	atf_check "$(prog)" socket
	atf_check -s exit:1 -e match:"busy" modunload compat_linux
	atf_check kill "$(cat holder)"
	wait
	atf_check modunload compat_linux
	# Nothing runs Linux programs now, and nothing is tapped.
	atf_check -o ignore ping -q -c 2 127.0.0.1
	atf_check -s not-exit:0 -e ignore "$(prog)" socket
	atf_check modload compat_linux
	atf_check "$(prog)" socket

	# Sockets closing while the module is being removed.
	ping -q -i 0.01 -c 1000000 127.0.0.1 >/dev/null 2>&1 &
	echo $! >pinger
	for j in 1 2 3 4; do
		(
			while [ ! -e stop ]; do
				"$(prog)" exec /rescue/sleep 0
			done
		) >/dev/null 2>&1 &
	done
	unloaded=0
	for i in $(seq 1000); do
		if modunload compat_linux 2>/dev/null; then
			unloaded=$((unloaded + 1))
			atf_check modload compat_linux
		fi
		sleep 0.01
	done
	touch stop
	kill "$(cat pinger)"
	wait
	echo "unloaded ${unloaded} times"
	atf_check "$(prog)" socket
}
unload_cleanup()
{
	[ ! -s holder ] || kill "$(cat holder)" 2>/dev/null
	[ ! -s pinger ] || kill "$(cat pinger)" 2>/dev/null
	touch stop
	modload compat_linux >/dev/null 2>&1
	[ ! -e had32 ] || modload compat_linux32 >/dev/null 2>&1
	return 0
}

atf_init_test_cases()
{
	local s

	for s in ${SECTIONS}; do
		atf_add_test_case "${s}"
		atf_add_test_case "${s}32"
	done
	atf_add_test_case unload
}
