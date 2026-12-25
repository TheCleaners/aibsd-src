#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

# A disk goes away while it is in use.  This needs a disk to spare, WHOSE
# CONTENTS ARE LOST, at ld(4), sd(4) or wd(4), a cd(4), which is only read,
# or a wedge, dk(4).  The configuration variable disk_detach.disk names it:
#
#	atf-run -v disk_detach.disk=ld1 t_disk_detach
#
# Without it nothing is run.  disk_detach.rounds is the number of times
# (default 10).  Meant for a virtual machine: a kernel that gets this
# wrong panics, or keeps processes that can't be killed.  Disks to use
# there: ld at virtio or nvme, sd and cd at vioscsi(4) or a USB disk, wd
# at ahcisata(4), and for dk a wedge on one of them.
#
# The test case "bus" takes away the parent of the disk.  It needs
# disk_detach.bus, the device whose rescan finds that parent again, such
# as pci0 for ld at virtio; not every bus can do it.

helper=detach_tester

# Every process that used the disk must be gone after this many seconds.
# ld_virtio(4) waits up to 30 for a flush and 30 for the transfers.
limit=90

alias=$PWD/alias
absent=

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

# Transfer until the disk is gone.  A small disk is soon at its end.
transfer()
{
	while [ ! -e stop ]; do
		dd "$@"
	done
}

setup()
{
	disk=$(atf_config_get disk_detach.disk "")
	[ -n "$disk" ] || atf_skip "disk_detach.disk is not set"
	rounds=$(atf_config_get disk_detach.rounds 10)

	readonly=false
	case $disk in
	ld[0-9]*|sd[0-9]*|wd[0-9]*|dk[0-9]*)
			;;
	cd[0-9]*)	readonly=true;;
	*)		atf_fail "$disk is not a disk this test knows";;
	esac
	if mount | grep -q "^/dev/${disk}[a-p]* " ||
	    [ "$(sysctl -n kern.root_device)" = "$disk" ]; then
		atf_fail "$disk is in use"
	fi

	parent=$(drvctl -n -p $disk device-parent) ||
	    atf_fail "there is no $disk"
	case $disk in
	dk*)	raw=/dev/r$disk;;
	*)	part=$(sysctl -n kern.rawpartition | tr 0-9 a-j)
		raw=/dev/r$disk$part;;
	esac
	[ -c $raw ] || atf_fail "there is no $raw"
}

# Another node for the same device, and one for a partition that is not
# there, to have opens that succeed and opens that fail side by side.
nodes()
{
	set -- $(stat -f '%Hr %Lr' $raw)
	atf_check -s exit:0 mknod $alias c $1 $2
	case $disk in
	dk*)	absent=$alias;;		# has no partitions
	*)	for p in p o n m l k j i h g f e; do
			[ -c /dev/r$disk$p ] || continue
			if ! dd if=/dev/r$disk$p of=/dev/null count=0 \
			    2>/dev/null; then
				absent=/dev/r$disk$p
				return
			fi
		done
		absent=$alias;;
	esac
}

# Open and close a node until the disk is gone.
opener()
{
	while [ ! -e stop ]; do
		dd if=$1 of=/dev/null count=0
	done
}

# Have the kernel ask for the size of the disk until the disk is gone.  It
# opens the disk for that, and closes it.
dumper()
{
	while [ ! -e stop ]; do
		swapctl -D $1
	done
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
		wait $p || true
	done
	pids=
}

force_detach()
{
	atf_check -s exit:0 -o ignore -e ignore \
	    modload -s dev=$disk "$@" $(atf_get_srcdir)/$helper/$helper.kmod
	atf_check -s exit:0 modunload $helper
}

reattach()
{
	case $disk in
	dk*)	# A wedge gets the first number that is free: its own.
		atf_check -s exit:0 -o ignore dkctl $parent makewedges
		;;
	*)	# An ATA bus is busy when its drive is back already.
		drvctl -r $parent || drvctl -p $disk >/dev/null ||
		    atf_fail "can't rescan $parent"
		;;
	esac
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
		$readonly || atf_check -s exit:0 -o ignore -e ignore \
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
		rm -f stop
		for j in 0 1 2 3 4 5 6 7; do
			$readonly || start transfer if=/dev/zero of=$raw bs=64k \
			    seek=$((j * 64)) count=1000000
			start transfer if=$raw of=/dev/null bs=2048 \
			    skip=$((j * 64)) count=100000000
		done
		$readonly || start flusher $disk
		$readonly || start flusher $disk
		sleep 1

		# It is open, so this must be refused.
		atf_check -s not-exit:0 -o ignore -e ignore drvctl -d $disk
		force_detach
		touch stop
		reap
		reattach
		i=$((i + 1))
	done
}
busy_cleanup()
{
	touch stop
	modunload $helper >/dev/null 2>&1 || true
}

atf_test_case opens cleanup
opens_head()
{
	atf_set "descr" "Detach a disk that is being opened, by two nodes"
	atf_set "require.user" "root"
	atf_set "timeout" "1800"
}
opens_body()
{
	setup
	nodes
	i=0
	while [ $i -lt $rounds ]; do
		rm -f stop
		for j in 0 1 2; do
			start opener $raw
			start opener $alias
			start opener $absent
		done
		sleep 2
		force_detach
		sleep 1
		touch stop
		reap
		reattach
		i=$((i + 1))
	done

	# Each open was closed: the disk can be detached without force.
	atf_check -s exit:0 drvctl -d $disk
	reattach
}
opens_cleanup()
{
	touch stop
	modunload $helper >/dev/null 2>&1 || true
}

atf_test_case dumpdev cleanup
dumpdev_head()
{
	atf_set "descr" "Detach a disk that is being made the dump device"
	atf_set "require.user" "root"
	atf_set "require.progs" "swapctl"
	atf_set "timeout" "1800"
}
dumpdev_body()
{
	setup
	blk=/dev/${raw#/dev/r}
	[ -b $blk ] || atf_fail "there is no $blk"
	swapctl -z | sed -n 's,^dump device is ,/dev/,p' >olddump
	i=0
	while [ $i -lt $rounds ]; do
		rm -f stop
		for j in 0 1 2 3; do
			start dumper $blk
		done
		sleep 2
		force_detach
		sleep 1
		touch stop
		reap
		reattach
		i=$((i + 1))
	done
	atf_check -s exit:0 drvctl -d $disk
	reattach
}
dumpdev_cleanup()
{
	touch stop
	modunload $helper >/dev/null 2>&1 || true
	[ -e olddump ] || return 0
	old=$(cat olddump)
	swapctl -D ${old:-none} >/dev/null 2>&1 ||
	    swapctl -D none >/dev/null 2>&1 || true
}

atf_test_case held cleanup
held_head()
{
	atf_set "descr" "Detach a disk that is open, then use it and close it"
	atf_set "require.user" "root"
	atf_set "timeout" "1200"
}
held_body()
{
	setup
	i=0
	while [ $i -lt $rounds ]; do
		exec 9<$raw
		atf_check -s exit:0 -o ignore -e ignore \
		    dd of=/dev/null bs=2048 count=1 <&9
		force_detach
		atf_check -s not-exit:0 -o ignore -e ignore \
		    dd of=/dev/null bs=2048 count=1 <&9
		reattach
		# The old descriptor stays dead, also with a new disk.
		atf_check -s not-exit:0 -o ignore -e ignore \
		    dd of=/dev/null bs=2048 count=1 <&9
		exec 9<&-
		i=$((i + 1))
	done
	atf_check -s exit:0 drvctl -d $disk
	reattach
}
held_cleanup()
{
	modunload $helper >/dev/null 2>&1 || true
}

atf_test_case twice cleanup
twice_head()
{
	atf_set "descr" "Detach a disk from four threads at a time"
	atf_set "require.user" "root"
	atf_set "timeout" "1200"
}
twice_body()
{
	setup
	i=0
	while [ $i -lt $rounds ]; do
		start dd if=$raw of=/dev/null bs=2048 count=100000000
		sleep 1
		force_detach -i threads=4
		reap
		reattach
		i=$((i + 1))
	done
}
twice_cleanup()
{
	modunload $helper >/dev/null 2>&1 || true
}

# Look for new devices at a bus until told to stop.
rescanner()
{
	while [ ! -e stop ]; do
		drvctl -r $1
	done
}

children()
{
	drvctl -nl $1 | wc -l
}

atf_test_case rescans cleanup
rescans_head()
{
	atf_set "descr" "Detach a disk while its bus is rescanned by several"
	atf_set "require.user" "root"
	atf_set "timeout" "1800"
}
rescans_body()
{
	setup
	case $disk in
	dk*)	atf_skip "the parent of a wedge is not rescanned";;
	esac
	before=$(children $parent)
	i=0
	while [ $i -lt $rounds ]; do
		rm -f stop
		for j in 0 1 2 3; do
			start rescanner $parent
		done
		for j in 0 1 2 3 4; do
			# Gone, or not back yet: both may be.
			drvctl -d $disk >/dev/null 2>&1 || true
			sleep 1
		done
		touch stop
		reap
		reattach
		# Nothing was found twice.
		after=$(children $parent)
		[ $after -eq $before ] ||
		    atf_fail "$parent had $before devices and has $after"
		i=$((i + 1))
	done
}
rescans_cleanup()
{
	touch stop
}

atf_test_case bus cleanup
bus_head()
{
	atf_set "descr" "Detach the parent of a disk while it is rescanned"
	atf_set "require.user" "root"
	atf_set "timeout" "1800"
}
bus_body()
{
	setup
	bus=$(atf_config_get disk_detach.bus "")
	[ -n "$bus" ] || atf_skip "disk_detach.bus is not set"
	i=0
	while [ $i -lt $rounds ]; do
		rm -f stop
		for j in 0 1 2 3; do
			start rescanner $parent
		done
		sleep 1
		atf_check -s exit:0 -o ignore -e ignore modload \
		    -s dev=$parent $(atf_get_srcdir)/$helper/$helper.kmod
		atf_check -s exit:0 modunload $helper
		touch stop
		reap
		atf_check -s exit:0 drvctl -r $bus
		n=0
		while ! drvctl -p $disk >/dev/null 2>&1; do
			n=$((n + 1))
			[ $n -lt 30 ] || atf_fail "$disk did not come back"
			sleep 1
		done
		i=$((i + 1))
	done
}
bus_cleanup()
{
	touch stop
	modunload $helper >/dev/null 2>&1 || true
}

atf_init_test_cases()
{
	atf_add_test_case idle
	atf_add_test_case busy
	atf_add_test_case opens
	atf_add_test_case dumpdev
	atf_add_test_case held
	atf_add_test_case twice
	atf_add_test_case rescans
	atf_add_test_case bus
}
