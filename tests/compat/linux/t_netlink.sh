#!/bin/sh
#
# Copyright (c) 2027 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

# The protocol is checked by h_netlink, the answers by comparing what
# h_netlink_dump prints with ifconfig(8), netstat(1), arp(8) and ndp(8).

netlink()
{
	echo "$(atf_get_srcdir)/h_netlink"
}

dump()
{
	"$(atf_get_srcdir)/h_netlink_dump" "$@" || atf_fail "dump $* failed"
}

# A test case that is one section of h_netlink.
section()
{
	local name="$1" user="$2" descr="$3"

	atf_test_case "${name}"
	eval "${name}_head() {
		atf_set descr '${descr}'
		[ -z '${user}' ] || atf_set require.user '${user}'
	}"
	eval "${name}_body() {
		h_ensure_emul_exists
		atf_check \"\$(netlink)\" ${name}
	}"
}

section socket "" "Creating netlink sockets, and those that cannot be"
section bind "" "Addresses, ports and peers of netlink sockets"
section ack "" "Errors and acknowledgements"
section malformed "" "Short, long and broken messages"
section trunc "" "Truncation and MSG_PEEK with MSG_TRUNC"
section poll "" "Readiness and blocking"
section dump "" "All dumps for all families are well formed"
section getlink "" "Asking for one link"
section getroute "" "Asking for the route to one address"
section strict "" "Strict header checks and dump filters"
section filters "" "Filters of dumps"
section overrun "" "Replies that do not fit are reported"

section disconnect "" "connect() leaves the kernel the peer"
section linger "" "close() with SO_LINGER returns"

atf_test_case quota cleanup
quota_head()
{
	atf_set "descr" "One user's unread replies do not stop another's"
	atf_set "require.user" "root"
	atf_set "require.kmods" "if_tap"
}
quota_body()
{
	h_ensure_emul_exists
	! ifconfig tap94 >/dev/null 2>&1 || atf_skip "tap94 exists"
	touch network
	atf_check ifconfig tap94 create
	atf_check ifconfig tap94 inet 10.94.255.1/24 up
	i=0
	while [ ${i} -lt 1000 ]; do
		route add -host "10.95.$((i / 250)).$((i % 250 + 1))" \
		    10.94.255.2 >/dev/null || atf_fail "route ${i}"
		i=$((i + 1))
	done
	atf_check "$(netlink)" quota
}
quota_cleanup()
{
	[ -e network ] || return 0
	i=0
	while [ ${i} -lt 1000 ]; do
		route delete -host "10.95.$((i / 250)).$((i % 250 + 1))" \
		    >/dev/null 2>&1
		i=$((i + 1))
	done
	ifconfig tap94 destroy
}

atf_test_case routeerr cleanup
routeerr_head()
{
	atf_set "descr" "Unreachable and blackhole routes give Linux's errors"
	atf_set "require.user" "root"
}
routeerr_body()
{
	h_ensure_emul_exists
	touch routes
	atf_check -o ignore route add -net 203.0.113.0/26 127.0.0.1 -reject
	atf_check -o ignore route add -net 203.0.113.64/26 127.0.0.1 \
	    -blackhole
	atf_check -o ignore route add -inet6 -net 2001:db8:dead::/48 ::1 \
	    -reject
	atf_check -o ignore route add -inet6 -net 2001:db8:beef::/48 ::1 \
	    -blackhole
	atf_check "$(netlink)" routeerr
}
routeerr_cleanup()
{
	[ -e routes ] || return 0
	route delete -net 203.0.113.0/26 >/dev/null 2>&1
	route delete -net 203.0.113.64/26 >/dev/null 2>&1
	route delete -inet6 -net 2001:db8:dead::/48 >/dev/null 2>&1
	route delete -inet6 -net 2001:db8:beef::/48 >/dev/null 2>&1
	return 0
}

section unsupported "" "Requests that are not answered here say so"
section unpriv "" "Dumps need no privilege, changes are refused for lack of it"

# The state that a refused change must leave alone.
snapshot()
{
	ifconfig -a
	netstat -rnL | awk '{ print $1, $2, $3, $NF }'
}

atf_test_case modify
modify_head()
{
	atf_set "descr" "Changes are refused, and nothing changes"
	atf_set "require.user" "root"
}
modify_body()
{
	h_ensure_emul_exists
	snapshot >before
	atf_check "$(netlink)" modify
	snapshot >after
	atf_check -o empty diff -u before after
}

IFACES="tap90 tap91 tap92 vlan90 bridge90 gif90"

# One of each kind of interface, with addresses, routes and neighbours.
setup_network()
{
	for i in ${IFACES}; do
		! ifconfig "${i}" >/dev/null 2>&1 || atf_skip "${i} exists"
	done
	touch network
	for i in tap90 tap91 vlan90 bridge90 gif90; do
		atf_check ifconfig "${i}" create
	done
	atf_check ifconfig tap90 inet 192.0.2.1/24 up
	atf_check ifconfig tap90 inet 192.0.2.7/32 alias
	atf_check ifconfig tap90 inet6 2001:db8:90::1/64 alias
	atf_check ifconfig tap90 inet6 2001:db8:90::2/128 alias
	atf_check ifconfig vlan90 vlan 90 vlanif tap90
	atf_check ifconfig vlan90 mtu 1400 up
	atf_check ifconfig bridge90 up
	atf_check ifconfig gif90 inet 198.51.100.1 198.51.100.2
	# tap91 stays down and without an address.
	atf_check -o ignore route add -net 203.0.113.0/24 192.0.2.254
	atf_check -o ignore route add -host 203.0.113.9 192.0.2.254 -reject
	atf_check -o ignore route add -net 198.18.0.0/15 127.0.0.1 -blackhole
	atf_check -o ignore route add -inet6 -net 2001:db8:91::/48 \
	    2001:db8:90::fe
	atf_check -o ignore arp -s 192.0.2.99 02:00:00:00:00:99
	atf_check -o ignore ndp -s 2001:db8:90::99 02:00:00:00:00:98
	# Wait for duplicate address detection to finish.
	atf_check ifconfig -w 10
}

cleanup_network()
{
	[ -e network ] || return 0
	route delete -net 203.0.113.0/24 >/dev/null 2>&1
	route delete -host 203.0.113.9 >/dev/null 2>&1
	route delete -net 198.18.0.0/15 >/dev/null 2>&1
	route delete -inet6 -net 2001:db8:91::/48 >/dev/null 2>&1
	for i in ${IFACES}; do
		ifconfig "${i}" destroy >/dev/null 2>&1
	done
	return 0
}

# Links as "name mtu address flags", the flags being those that mean the
# same on both systems.
ifconfig_links()
{
	for i in $(ifconfig -l); do
		ifconfig "${i}" | awk -v name="${i}" '
		NR == 1 {
			split($0, f, /[<>]/)
			n = split(f[2], names, ",")
			for (i = 1; i <= n; i++)
				has[names[i]] = 1
			mtu = $NF
		}
		$1 == "address:" { addr = $2 }
		END {
			flags = ""
			m = split("UP BROADCAST DEBUG LOOPBACK POINTOPOINT " \
			    "NOARP PROMISC ALLMULTI MULTICAST", want, " ")
			for (i = 1; i <= m; i++)
				if (has[want[i]])
					flags = flags want[i] ","
			if (has["LOOPBACK"])
				addr = "00:00:00:00:00:00"
			print name, mtu, (addr == "" ? "-" : addr), flags
		}'
	done | sort
}

netlink_links()
{
	dump link | awk '
	function bit(v, b) { return int(v / b) % 2 }
	function hex(s,    i, v) {
		for (i = 3; i <= length(s); i++)
			v = v * 16 + index("0123456789abcdef", \
			    substr(s, i, 1)) - 1
		return v
	}
	{
		addr = "-"
		for (i = 3; i < NF; i += 2) {
			if ($i == "flags") fl = hex($(i + 1))
			if ($i == "mtu") mtu = $(i + 1)
			if ($i == "addr") addr = $(i + 1)
		}
		s = ""
		n = split("UP:1 BROADCAST:2 DEBUG:4 LOOPBACK:8 " \
		    "POINTOPOINT:16 NOARP:128 PROMISC:256 ALLMULTI:512 " \
		    "MULTICAST:4096", want, " ")
		for (i = 1; i <= n; i++) {
			split(want[i], w, ":")
			if (bit(fl, w[2]))
				s = s w[1] ","
		}
		print $2, mtu, addr, s
	}' | sort
}

atf_test_case links cleanup
links_head()
{
	atf_set "descr" "Links agree with ifconfig(8)"
	atf_set "require.user" "root"
	atf_set "require.kmods" "if_tap if_vlan if_bridge if_gif"
}
links_body()
{
	h_ensure_emul_exists
	setup_network

	ifconfig_links >expected
	netlink_links >got
	atf_check -o empty diff -u expected got

	# The indexes are those that netstat shows as link#N.
	dump link >links
	netstat -rn | awk '$2 ~ /^link#/ && $3 ~ /C/ {
		sub("link#", "", $2); print $NF, $2 }' | sort -u >expected
	atf_check test -s expected
	while read -r name index; do
		atf_check -o ignore \
		    grep "^link ${name} index ${index} " links
	done <expected

	# One link, by name.
	atf_check -o match:"^link tap90 .* mtu 1500 " \
	    "$(atf_get_srcdir)/h_netlink_dump" getlink tap90
	atf_check -s exit:2 -o inline:"error 19\n" \
	    "$(atf_get_srcdir)/h_netlink_dump" getlink tap99

	# An interface that is down says so, one that is up and without a
	# carrier is not "lower up".
	atf_check -o match:"^link tap91 .* flags 0x1002 .* state 2 " \
	    grep "^link tap91 " links
	atf_check -o match:"^link tap90 .* flags 0x1003 .* state 2 " \
	    grep "^link tap90 " links
	atf_check -o match:"^link lo0 .* flags 0x11049 type 772 " \
	    grep "^link lo0 " links
}
links_cleanup()
{
	cleanup_network
}

# Addresses as "name family address/prefixlen [peer address]".
ifconfig_addrs()
{
	ifconfig -a | awk '
	/^[a-z]/ { name = substr($1, 1, length($1) - 1) }
	$1 == "inet" || $1 == "inet6" {
		split($2, a, "/")
		sub("%.*", "", a[1])
		peer = ""
		if ($3 == "->" && $4 != "flags") {
			p = $4
			sub("[%/].*", "", p)
			peer = " peer " p
		}
		len = $2
		sub(".*/", "", len)
		print name, $1, a[1] "/" len peer
	}' | sort
}

netlink_addrs()
{
	dump addr "$@" | awk '{
		peer = ""
		for (i = 5; i < NF; i += 2)
			if ($i == "peer")
				peer = " peer " $(i + 1)
		print $2, $3, $4 peer
	}' | sort
}

atf_test_case addresses cleanup
addresses_head()
{
	atf_set "descr" "Addresses agree with ifconfig(8)"
	atf_set "require.user" "root"
	atf_set "require.kmods" "if_tap if_vlan if_bridge if_gif"
}
addresses_body()
{
	h_ensure_emul_exists
	setup_network

	ifconfig_addrs >expected
	netlink_addrs >got
	atf_check -o empty diff -u expected got

	awk '$2 == "inet"' expected >expected4
	netlink_addrs 4 >got
	atf_check -o empty diff -u expected4 got
	awk '$2 == "inet6"' expected >expected6
	netlink_addrs 6 >got
	atf_check -o empty diff -u expected6 got

	dump addr >addrs
	atf_check -o match:"scope 254" grep "^addr lo0 inet 127.0.0.1/8 " addrs
	atf_check -o match:"scope 254" grep "^addr lo0 inet6 ::1/128 " addrs
	atf_check -o match:"scope 253" grep "^addr lo0 inet6 fe80::1/64 " addrs
	atf_check -o match:"scope 0 .* brd 192.0.2.255" \
	    grep "^addr tap90 inet 192.0.2.1/24 " addrs
	atf_check -s exit:1 grep "^addr tap91 " addrs
}
addresses_cleanup()
{
	cleanup_network
}

# Routes as "family destination/prefixlen interface [gateway]".
netstat_routes()
{
	for af in inet inet6; do
		netstat -rn -f "${af}" | awk -v af="${af}" '
		$1 == "Destination" { on = 1; next }
		!on || NF < 7 { next }
		# Neighbor entries are listed here too.
		$3 ~ /L/ { next }
		{
			dst = $1
			len = ""
			if (dst ~ "/") {
				len = dst
				sub(".*/", "", len)
				sub("/.*", "", dst)
			}
			sub("%.*", "", dst)
			# netstat(1) shows the interface index that the
			# kernel keeps inside these addresses.
			sub("^ff01:[0-9a-f]+::", "ff01::", dst)
			if (dst == "default") {
				dst = af == "inet" ? "0.0.0.0" : "::"
				len = 0
			}
			if (af == "inet") {
				n = split(dst, q, ".")
				if (len == "")
					len = n == 4 ? 32 : n * 8
				for (; n < 4; n++)
					dst = dst ".0"
			} else if (len == "")
				len = 128
			gw = ""
			if ($3 ~ /G/) {
				gw = $2
				sub("%.*", "", gw)
				gw = " " gw
			}
			print af, dst "/" len, $NF gw
		}'
	done | sort
}

netlink_routes()
{
	dump route "$@" | awk '{
		gw = ""
		if ($4 == "via") {
			gw = " " $5
			dev = $7
		} else
			dev = $5
		print $2, $3, dev gw
	}' | sort
}

atf_test_case routes cleanup
routes_head()
{
	atf_set "descr" "Routes agree with netstat(1)"
	atf_set "require.user" "root"
	atf_set "require.kmods" "if_tap if_vlan if_bridge if_gif"
}
routes_body()
{
	h_ensure_emul_exists
	setup_network

	netstat_routes >expected
	netlink_routes >got
	atf_check -o empty diff -u expected got
	awk '$1 == "inet"' expected >expected4
	netlink_routes 4 >got
	atf_check -o empty diff -u expected4 got
	awk '$1 == "inet6"' expected >expected6
	netlink_routes 6 >got
	atf_check -o empty diff -u expected6 got

	dump route >routes
	# table 254 is the main one, 255 the local one; type 1 unicast,
	# 2 local, 5 multicast, 6 blackhole, 7 unreachable.
	atf_check -o match:"table 254 type 1 scope 253 proto 2 src 192.0.2.1" \
	    grep "^route inet 192.0.2.0/24 dev tap90 " routes
	atf_check -o match:"table 255 type 2 scope 254" \
	    grep "^route inet 192.0.2.1/32 dev lo0 " routes
	atf_check -o match:"table 254 type 1 scope 0 proto 4" \
	    grep "^route inet 203.0.113.0/24 via 192.0.2.254 " routes
	atf_check -o match:"table 254 type 7 " \
	    grep "^route inet 203.0.113.9/32 " routes
	atf_check -o match:"table 254 type 6 " \
	    grep "^route inet 198.18.0.0/15 " routes
	atf_check -o match:"via 2001:db8:90::fe dev tap90 table 254 type 1" \
	    grep "^route inet6 2001:db8:91::/48 " routes
	atf_check -o match:"table 255 type 5 " \
	    grep -m 1 "^route inet6 ff" routes

	# The route to one address.
	atf_check -o match:"^route inet 203.0.113.5/32 via 192.0.2.254 dev tap90 .* src 192.0.2.1" \
	    "$(atf_get_srcdir)/h_netlink_dump" getroute 203.0.113.5
	atf_check -o match:"^route inet 192.0.2.40/32 dev tap90 .* src 192.0.2.1" \
	    "$(atf_get_srcdir)/h_netlink_dump" getroute 192.0.2.40
	atf_check -o match:"^route inet 192.0.2.1/32 dev lo0 table 255 type 2 " \
	    "$(atf_get_srcdir)/h_netlink_dump" getroute 192.0.2.1
	atf_check -o match:"^route inet6 2001:db8:91::5/128 via 2001:db8:90::fe dev tap90 .* src 2001:db8:90::1" \
	    "$(atf_get_srcdir)/h_netlink_dump" getroute 2001:db8:91::5
	atf_check -s exit:2 -o inline:"error 113\n" \
	    "$(atf_get_srcdir)/h_netlink_dump" getroute 203.0.113.9
	atf_check -s exit:2 -o inline:"error 22\n" \
	    "$(atf_get_srcdir)/h_netlink_dump" getroute 198.18.0.1
	if ! netstat -rn -f inet6 | grep -q '^default'; then
		atf_check -s exit:2 -o inline:"error 101\n" \
		    "$(atf_get_srcdir)/h_netlink_dump" getroute 3000::1
	fi
}
routes_cleanup()
{
	cleanup_network
}

atf_test_case neighbors cleanup
neighbors_head()
{
	atf_set "descr" "Neighbors agree with arp(8) and ndp(8)"
	atf_set "require.user" "root"
	atf_set "require.kmods" "if_tap if_vlan if_bridge if_gif"
}
neighbors_body()
{
	h_ensure_emul_exists
	setup_network

	# Static entries do not come and go with traffic.
	dump neigh >neigh
	atf_check -o match:"lladdr 02:00:00:00:00:99 state 0x80 " \
	    grep "^neigh inet 192.0.2.99 dev tap90 " neigh
	atf_check -o match:"lladdr 02:00:00:00:00:98 state 0x80 " \
	    grep "^neigh inet6 2001:db8:90::99 dev tap90 " neigh

	arp -an | awk '$3 == "at" && $7 == "permanent" {
		gsub("[()]", "", $2); print "inet", $2, $6, $4 }' |
	    sort >expected
	ndp -an | awk '$4 == "permanent" {
		sub("%.*", "", $1); print "inet6", $1, $3, $2 }' |
	    sort >>expected
	awk '$9 == "0x80" { print $2, $3, $5, $7 }' neigh | sort >got
	sort -o expected expected
	atf_check -o empty diff -u expected got

	atf_check -o not-match:"inet6" \
	    "$(atf_get_srcdir)/h_netlink_dump" neigh 4
	atf_check -o not-match:"neigh inet " \
	    "$(atf_get_srcdir)/h_netlink_dump" neigh 6
}
neighbors_cleanup()
{
	cleanup_network
}

atf_test_case large cleanup
large_head()
{
	atf_set "descr" "Dumps that do not fit the buffers arrive whole"
	atf_set "require.user" "root"
	atf_set "require.kmods" "if_tap"
}
large_body()
{
	h_ensure_emul_exists
	! ifconfig tap92 >/dev/null 2>&1 || atf_skip "tap92 exists"
	touch network
	atf_check ifconfig tap92 create
	i=0
	while [ ${i} -lt 600 ]; do
		ifconfig tap92 inet \
		    "10.90.$((i / 250)).$((i % 250 + 1))/32" alias ||
		    atf_fail "alias ${i}"
		i=$((i + 1))
	done
	index=$(dump link | awk '$2 == "tap92" { print $4 }')
	atf_check "$(netlink)" large "${index}" 600
}
large_cleanup()
{
	[ ! -e network ] || ifconfig tap92 destroy
}

atf_test_case churn cleanup
churn_head()
{
	atf_set "descr" "Dumps while interfaces, addresses and routes come" \
	    "and go"
	atf_set "require.user" "root"
	atf_set "require.kmods" "if_tap if_vlan if_bridge"
	atf_set "timeout" "600"
}
churn_body()
{
	h_ensure_emul_exists
	for i in tap93 vlan93 bridge93; do
		! ifconfig "${i}" >/dev/null 2>&1 || atf_skip "${i} exists"
	done
	touch network
	(
		while [ ! -e stop ]; do
			ifconfig tap93 create
			ifconfig tap93 inet 192.0.2.129/28 up
			ifconfig tap93 inet6 2001:db8:93::1/64 alias
			ifconfig vlan93 create vlan 93 vlanif tap93 up
			ifconfig bridge93 create up
			arp -s 192.0.2.130 02:00:00:00:00:93
			route add -net 203.0.113.128/26 192.0.2.130
			route delete -net 203.0.113.128/26
			ifconfig bridge93 destroy
			ifconfig vlan93 destroy
			ifconfig tap93 destroy
			echo . >>rounds
		done
	) >/dev/null 2>&1 &
	atf_check "$(netlink)" stress 50000
	touch stop
	wait
	atf_check test -s rounds
	echo "the interfaces came and went $(grep -c . rounds) times"
}
churn_cleanup()
{
	[ -e network ] || return 0
	touch stop
	sleep 2
	route delete -net 203.0.113.128/26 >/dev/null 2>&1
	for i in bridge93 vlan93 tap93; do
		ifconfig "${i}" destroy >/dev/null 2>&1
	done
	return 0
}

module_source()
{
	modstat | awk -v m="$1" '$1 == m { print $3 }'
}

atf_test_case unload cleanup
unload_head()
{
	atf_set "descr" "The module stays while a netlink socket is open," \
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

	# The socket outlives the Linux program that made it.
	"$(netlink)" hold /rescue/sh -c \
	    'echo $$ >holder; exec /rescue/sleep 600' &
	for i in $(seq 100); do
		[ -s holder ] && break
		sleep 0.1
	done
	atf_check test -s holder
	atf_check -s exit:1 -e match:"busy" modunload compat_linux
	# Still there, and working.
	atf_check "$(netlink)" getlink
	atf_check -s exit:1 -e match:"busy" modunload compat_linux
	atf_check kill "$(cat holder)"
	wait
	atf_check modunload compat_linux
	# Nothing runs Linux programs now.
	atf_check -s not-exit:0 -e ignore "$(netlink)" getlink
	atf_check modload compat_linux
	atf_check "$(netlink)" getlink

	# Sockets closing while the module is being removed.
	for j in 1 2 3 4; do
		(
			while [ ! -e stop ]; do
				"$(netlink)" hold /rescue/sleep 0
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
	wait
	echo "unloaded ${unloaded} times"
	atf_check "$(netlink)" getlink
}
unload_cleanup()
{
	[ ! -s holder ] || kill "$(cat holder)" 2>/dev/null
	touch stop
	modload compat_linux >/dev/null 2>&1
	[ ! -e had32 ] || modload compat_linux32 >/dev/null 2>&1
	return 0
}

atf_init_test_cases()
{
	for s in socket bind ack malformed trunc poll dump getlink getroute \
	    strict filters overrun disconnect linger quota \
	    routeerr unsupported unpriv modify links addresses routes \
	    neighbors large churn unload; do
		atf_add_test_case "${s}"
	done
}
