#!/bin/sh
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

atf_test_case procfs cleanup
procfs_head() {
	atf_set "descr" "Tests what Linux programs find in /proc about" \
		"themselves"
	atf_set "require.user" "root"
}

procfs_body() {
	h_ensure_emul_exists
	mkdir proc
	atf_check mount -t procfs -o linux procfs $(pwd)/proc
	atf_check -s exit:0 "$(atf_get_srcdir)/h_procfs"
}

procfs_cleanup() {
	umount $(pwd)/proc
}

atf_test_case zombie cleanup
zombie_head() {
	atf_set "descr" "A process that has exited stays in /proc until" \
	    "it is waited for"
	atf_set "require.user" "root"
}

zombie_body() {
	h_ensure_emul_exists
	mkdir proc
	atf_check mount -t procfs -o linux procfs $(pwd)/proc
	atf_check -s exit:0 "$(atf_get_srcdir)/h_procfs_zombie"
}

zombie_cleanup() {
	umount $(pwd)/proc
}

atf_test_case self_exec cleanup
self_exec_head() {
	atf_set "descr" "A program can execute itself through /proc, on a" \
	    "native mount as on a Linux one"
	atf_set "require.user" "root"
}

self_exec_body() {
	mkdir proc
	atf_check mount -t procfs procfs $(pwd)/proc
	for name in file exe; do
		atf_check -o inline:"$name\n" /bin/sh -c \
		    "exec $(pwd)/proc/curproc/$name -c 'echo $name'"
	done
	atf_check -o inline:"fd\n" /bin/sh -c \
	    "exec 3</bin/sh; exec $(pwd)/proc/curproc/fd/3 -c 'echo fd'"
}

self_exec_cleanup() {
	umount $(pwd)/proc
}

atf_test_case held cleanup
held_head() {
	atf_set "descr" "A descriptor kept over the reaping of its" \
	    "process says that it is gone, and a forced unmount takes it"
	atf_set "require.user" "root"
}

held_body() {
	mkdir proc
	atf_check mount -t procfs -o linux procfs $(pwd)/proc
	cat >script <<'END'
sleep 1 &
exec 3<proc/$!/stat
wait
cat <&3 >/dev/null 2>err && exit 11
grep -q "No such process" err || exit 12
umount "$PWD/proc" 2>/dev/null && exit 13
umount -f "$PWD/proc" || exit 14
cat <&3 >/dev/null 2>&1 && exit 15
exit 0
END
	atf_check -s exit:0 /bin/sh script
}

held_cleanup() {
	umount -f $(pwd)/proc 2>/dev/null || true
}

atf_test_case oom_score_adj cleanup
oom_score_adj_head() {
	atf_set "descr" "The value a process gives the out-of-memory killer" \
	    "of Linux is kept, inherited and guarded as Linux does"
	atf_set "require.user" "root"
}

oom_score_adj_body() {
	mkdir proc
	atf_check mount -t procfs -o linux procfs $(pwd)/proc
	cat >script <<'END'
f=proc/$$/oom_score_adj
[ "$(cat $f)" = 0 ] || exit 10
echo 500 >$f || exit 11
[ "$(cat $f)" = 500 ] || exit 12
# a child has its parent's value, as its own
/bin/sh -c '[ "$(cat proc/$$/oom_score_adj)" = 500 ] &&
    echo 100 >proc/$$/oom_score_adj' || exit 13
[ "$(cat $f)" = 500 ] || exit 14
for bad in 1001 -1001 x "" 1x "1 2" 99999999999999999999; do
	echo "$bad" >$f 2>/dev/null && exit 15
done
[ "$(cat $f)" = 500 ] || exit 16
printf 7 >$f || exit 17
[ "$(cat $f)" = 7 ] || exit 18
echo -300 >$f || exit 19
[ "$(cat $f)" = -300 ] || exit 20
END
	atf_check -s exit:0 /bin/sh script

	# Without privilege it goes up, and down to where root left it.
	cat >unpriv <<'END'
f=proc/$$/oom_score_adj
echo -100 >$f || exit 10	# set by root: the floor
exec su -m nobody -c '
	f=proc/$$/oom_score_adj
	echo 200 >$f || exit 11
	echo -100 >$f || exit 12
	echo -101 >$f 2>/dev/null && exit 13
	[ "$(cat $f)" = -100 ] || exit 14
	[ "$(cat proc/1/oom_score_adj)" = 0 ] || exit 15
	echo 1 2>/dev/null >proc/1/oom_score_adj && exit 16
	exit 0
'
END
	chmod 755 .
	chmod 644 unpriv
	atf_check -s exit:0 /bin/sh unpriv
}

oom_score_adj_cleanup() {
	umount -f $(pwd)/proc 2>/dev/null || true
}

# The files of /proc/net are read with awk here: what matters is what each
# field says, which is what Linux says too.
atf_test_case net cleanup
net_head() {
	atf_set "descr" "The interfaces, IPv4 routes and IPv6 addresses in" \
	    "/proc/net"
	atf_set "require.user" "root"
	atf_set "require.kmods" "if_tap"
}

net_body() {
	h_ensure_emul_exists
	mkdir proc
	atf_check mount -t procfs -o linux procfs $(pwd)/proc
	atf_check -o inline:"dev\nif_inet6\nroute\n" ls proc/net

	! ifconfig tap92 >/dev/null 2>&1 || atf_skip "tap92 exists"
	touch tap.made
	atf_check ifconfig tap92 create
	atf_check ifconfig tap92 up
	atf_check ifconfig tap92 inet 192.0.2.1/24
	atf_check ifconfig tap92 inet6 2001:db8::1/64
	atf_check -o ignore route -n add -net 198.51.100.0/24 192.0.2.2
	atf_check -o ignore route -n add -host 203.0.113.7 192.0.2.2
	atf_check -o ignore ping -n -c 1 127.0.0.1

	# Two lines of titles, then a name and 16 numbers.
	atf_check -o match:'^Inter-\|   Receive' \
	    -o match:'^ face \|bytes    packets errs' cat proc/net/dev
	atf_check awk '
	    NR > 2 { sub(":", " "); if (NF != 17) exit 1; seen[$1] = $3 + 0 }
	    END { exit !("tap92" in seen && seen["lo0"] >= 1) }' proc/net/dev

	# Addresses and masks are the numbers of their four bytes, loaded.
	atf_check awk '
	    length($0) != 127 { exit 1 }
	    NR == 1 { exit !($1 == "Iface" && $2 == "Destination") }' \
	    proc/net/route
	atf_check awk -F'\t' '
	    $1 == "tap92" { r[$2 " " $8] = $3 " " $4 }
	    END { exit !(r["000200C0 00FFFFFF"] == "00000000 0001" &&
		r["006433C6 00FFFFFF"] == "020200C0 0003" &&
		r["077100CB FFFFFFFF"] == "020200C0 0007" &&
		!("010200C0 FFFFFFFF" in r)) }' proc/net/route

	# Address, index, prefix length, scope, flags, name.
	atf_check awk '
	    $1 == "20010db8000000000000000000000001" && $6 == "tap92" {
		global = $3 " " $4 }
	    $1 == "00000000000000000000000000000001" && $6 == "lo0" {
		loop = $3 " " $4 }
	    $6 == "tap92" && $1 ~ /^fe80000000000000/ { link = $3 " " $4 }
	    END { exit !(global == "40 00" && loop == "80 10" &&
		link == "40 20") }' proc/net/if_inet6

	# Read a few bytes at a time, it is the same file.
	atf_check -o save:whole cat proc/net/route
	atf_check -o file:whole -e ignore dd if=proc/net/route bs=7
}

net_cleanup() {
	umount $(pwd)/proc
	[ -f tap.made ] && ifconfig tap92 destroy
}

atf_init_test_cases() {
	atf_add_test_case oom_score_adj
	atf_add_test_case zombie
	atf_add_test_case held
	atf_add_test_case procfs
	atf_add_test_case self_exec
	atf_add_test_case net
}
