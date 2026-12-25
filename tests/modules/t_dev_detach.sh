#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

# A device with character nodes goes away while programs use the nodes.
# The configuration variable dev_detach.dev names the device and its nodes:
#
#	atf-run -v dev_detach.dev=uhid0=/dev/uhid0 t_dev_detach
#	atf-run -v dev_detach.dev=midi0=/dev/rmidi0,/dev/sequencer0 ...
#
# The nodes are opened for reading, and are not written to.  Without the
# variable nothing is run.  Further variables:
#
#	dev_detach.rounds	number of times (default 10)
#	dev_detach.detach	device to detach (default: the device itself);
#				a parent takes the device along, like a USB
#				device that is unplugged
#	dev_detach.rescan	device to rescan, which finds the device again
#				(default: the parent of the detached one; for a
#				function of a USB device with several, the hub)
#
# Meant for a virtual machine with emulated devices, or a machine to
# spare: a kernel that gets this wrong panics, or keeps processes that
# can't be killed.
#
# Worth a run: at a USB bus uhid, ucom (dtyU), ulpt, ugen, midi, audio,
# video, scsibus of a USB disk; atabus, nvme, com, gpio, iic, wsmouse.

helper=detach_tester

# Every process that used the nodes must be gone after this many seconds.
limit=60

pids=

start()
{
	"$@" >/dev/null 2>&1 &
	pids="$pids $!"
}

setup()
{
	arg=$(atf_config_get dev_detach.dev "")
	[ -n "$arg" ] || atf_skip "dev_detach.dev is not set"
	rounds=$(atf_config_get dev_detach.rounds 10)

	dev=${arg%%=*}
	nodes=$(echo ${arg#*=} | tr , ' ')
	[ "$dev" != "$arg" ] || atf_fail "$arg names no nodes"
	drvctl -p $dev >/dev/null || atf_fail "there is no $dev"
	detach=$(atf_config_get dev_detach.detach $dev)
	parent=$(drvctl -n -p $detach device-parent) ||
	    atf_fail "there is no $detach"
	rescan=$(atf_config_get dev_detach.rescan $parent)
	for node in $nodes; do
		[ -c $node ] || atf_fail "there is no $node"
	done
}

# Open and close a node.
opener()
{
	while [ ! -e stop ]; do
		: <$1
	done
}

# Read what comes.  Many devices have nothing to say: this sleeps.
reader()
{
	while [ ! -e stop ]; do
		dd if=$1 of=/dev/null bs=4096
	done
}

# Wait for the processes, which must end by themselves.
reap()
{
	n=0
	for p in $pids; do
		while kill -0 $p 2>/dev/null; do
			[ $n -lt $limit ] ||
			    atf_fail "process $p still waits for $dev"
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
	    modload -s dev=$detach "$@" $(atf_get_srcdir)/$helper/$helper.kmod
	atf_check -s exit:0 modunload $helper
}

reattach()
{
	atf_check -s exit:0 drvctl -r $rescan
	n=0
	while ! drvctl -p $dev >/dev/null 2>&1; do
		n=$((n + 1))
		[ $n -lt 30 ] || atf_fail "$dev did not come back"
		sleep 1
	done
}

# After the detach each open has to fail.
gone()
{
	for node in $nodes; do
		atf_check -s not-exit:0 -o ignore -e ignore \
		    sh -c ": <$node"
	done
}

atf_test_case held cleanup
held_head()
{
	atf_set "descr" "Detach a device with open nodes, use them, close them"
	atf_set "require.user" "root"
	atf_set "timeout" "1200"
}
held_body()
{
	setup
	i=0
	while [ $i -lt $rounds ]; do
		for node in $nodes; do
			exec 9<$node
			force_detach
			gone
			# No matter what this says, it has to return.
			dd of=/dev/null bs=4096 count=1 <&9 >/dev/null 2>&1 &
			pids=$!
			reap
			exec 9<&-
			reattach
		done
		i=$((i + 1))
	done
}
held_cleanup()
{
	modunload $helper >/dev/null 2>&1 || true
}

atf_test_case busy cleanup
busy_head()
{
	atf_set "descr" "Detach a device while its nodes are opened and read"
	atf_set "require.user" "root"
	atf_set "timeout" "1800"
}
busy_body()
{
	setup
	i=0
	while [ $i -lt $rounds ]; do
		rm -f stop
		for node in $nodes; do
			start opener $node
			start opener $node
			start reader $node
		done
		sleep 2
		force_detach
		touch stop
		reap
		gone
		reattach
		i=$((i + 1))
	done
}
busy_cleanup()
{
	touch stop
	modunload $helper >/dev/null 2>&1 || true
}

atf_test_case waited cleanup
waited_head()
{
	atf_set "descr" "Detach a device in poll(2) and kevent(2)"
	atf_set "require.user" "root"
	atf_set "timeout" "1200"
}
waited_body()
{
	setup
	i=0
	while [ $i -lt $rounds ]; do
		for node in $nodes; do
			start $(atf_get_srcdir)/h_devwait $node 5
			sleep 2
			force_detach
			reap
			reattach
		done
		i=$((i + 1))
	done
}
waited_cleanup()
{
	modunload $helper >/dev/null 2>&1 || true
}

atf_test_case twice cleanup
twice_head()
{
	atf_set "descr" "Detach a device from four threads at a time"
	atf_set "require.user" "root"
	atf_set "timeout" "1200"
}
twice_body()
{
	setup
	i=0
	while [ $i -lt $rounds ]; do
		force_detach -i threads=4
		gone
		reattach
		i=$((i + 1))
	done
}
twice_cleanup()
{
	modunload $helper >/dev/null 2>&1 || true
}

atf_init_test_cases()
{
	atf_add_test_case held
	atf_add_test_case busy
	atf_add_test_case waited
	atf_add_test_case twice
}
