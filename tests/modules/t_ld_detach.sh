#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

# A disk at ld(4) goes away while it is in use.  This needs a disk to
# spare, WHOSE CONTENTS ARE LOST, named by the configuration variable
# ld_detach.disk, as in
#
#	atf-run -v ld_detach.disk=ld1 t_ld_detach
#
# Without it nothing is run.  ld_detach.rounds is the number of times
# (default 10).  Meant for a virtual machine: a kernel that gets this
# wrong panics, or keeps processes that can't be killed.

helper=detach_tester

# Every process that used the disk must be gone after this many seconds.
# ld_virtio(4) waits up to 30 for a flush and 30 for the transfers.
limit=90

pids=

start()
{
	"$@" >/dev/null 2>&1 &
	pids="$pids $!"
}

flusher()
{
	while dkctl $1 synccache; do
		:
	done
}

setup()
{
	disk=$(atf_config_get ld_detach.disk "")
	[ -n "$disk" ] || atf_skip "ld_detach.disk is not set"
	rounds=$(atf_config_get ld_detach.rounds 10)

	case $disk in
	ld[0-9]*)	;;
	*)		atf_fail "$disk is not an ld(4)";;
	esac
	if mount | grep -q "^/dev/${disk}[a-p] " ||
	    [ "$(sysctl -n kern.root_device)" = "$disk" ]; then
		atf_fail "$disk is in use"
	fi

	parent=$(drvctl -n -p $disk device-parent) ||
	    atf_fail "there is no $disk"
	part=$(sysctl -n kern.rawpartition | tr 0-9 a-j)
	raw=/dev/r$disk$part
	[ -c $raw ] || atf_fail "there is no $raw"
}

# Wait for the processes, which must end by themselves.
reap()
{
	n=0
	for p in $pids; do
		while kill -0 $p 2>/dev/null; do
			[ $n -lt $limit ] ||
			    atf_fail "process $p still waits for $disk"
			n=$((n + 1))
			sleep 1
		done
		wait $p
	done
	pids=
}

force_detach()
{
	atf_check -s exit:0 -o ignore -e ignore \
	    modload -s dev=$disk $(atf_get_srcdir)/$helper/$helper.kmod
	atf_check -s exit:0 modunload $helper
}

reattach()
{
	atf_check -s exit:0 drvctl -r $parent
	n=0
	while ! drvctl -p $disk >/dev/null 2>&1; do
		n=$((n + 1))
		[ $n -lt 30 ] || atf_fail "$disk did not come back"
		sleep 1
	done
	atf_check -s exit:0 -o ignore -e ignore \
	    dd if=$raw of=/dev/null bs=64k count=16
}

atf_test_case idle cleanup
idle_head()
{
	atf_set "descr" "Detach a disk that nobody uses, and attach it again"
	atf_set "require.user" "root"
	atf_set "timeout" "1200"
}
idle_body()
{
	setup
	i=0
	while [ $i -lt $rounds ]; do
		atf_check -s exit:0 -o ignore -e ignore \
		    dd if=/dev/zero of=$raw bs=64k count=64
		atf_check -s exit:0 drvctl -d $disk
		reattach
		i=$((i + 1))
	done
}
idle_cleanup()
{
	:
}

atf_test_case busy cleanup
busy_head()
{
	atf_set "descr" "Detach a disk with transfers and flushes in flight"
	atf_set "require.user" "root"
	atf_set "timeout" "1800"
}
busy_body()
{
	setup
	i=0
	while [ $i -lt $rounds ]; do
		# Writes that fill the queue, reads, and cache flushes.
		for j in 0 1 2 3 4 5 6 7; do
			start dd if=/dev/zero of=$raw bs=64k \
			    seek=$((j * 64)) count=1000000
			start dd if=$raw of=/dev/null bs=512 \
			    skip=$((j * 64)) count=100000000
		done
		start flusher $disk
		start flusher $disk
		sleep 1

		# It is open, so this must be refused.
		atf_check -s not-exit:0 -o ignore -e ignore drvctl -d $disk
		force_detach
		reap
		reattach
		i=$((i + 1))
	done
}
busy_cleanup()
{
	modunload $helper >/dev/null 2>&1 || true
}

atf_init_test_cases()
{
	atf_add_test_case idle
	atf_add_test_case busy
}
