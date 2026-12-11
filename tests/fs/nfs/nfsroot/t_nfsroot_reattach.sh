# $NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors.
#
# SPDX-License-Identifier: BSD-2-Clause
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions
# are met:
# 1. Redistributions of source code must retain the above copyright
#    notice, this list of conditions and the following disclaimer.
# 2. Redistributions in binary form must reproduce the above copyright
#    notice, this list of conditions and the following disclaimer in the
#    documentation and/or other materials provided with the distribution.
#
# THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
# ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
# IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
# ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
# FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
# DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
# OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
# HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
# LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
# OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
# SUCH DAMAGE.
#

# A diskless root whose network interface detaches and attaches again:
# the kernel sets the interface up again with the root's address and the
# root goes on (sys/nfs/nfs_bootroot.c).  Runs only on a machine whose
# root is on NFS over an interface on a PCI virtio device (a virtual
# machine booted from the network); everything else is skipped.

atf_test_case reattach cleanup
reattach_head()
{
	atf_set "descr" "The root's interface detaches and attaches again: " \
	    "its address comes back without userland, the root answers"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}

# The devices the test needs: the path's interface and the virtio
# device it is attached at (rescanned on its "virtio" attribute).
find_devices()
{
	ifname=$(sysctl -n vfs.nfs.root.path 2>/dev/null)
	[ -n "${ifname}" ] || atf_skip "the root is not a diskless NFS root"
	case "${ifname}" in
	vioif*)	;;
	*)	atf_skip "the root's interface ${ifname} is not on virtio" ;;
	esac
	vdev=$(dmesg | sed -n "s/^.*${ifname} at \(virtio[0-9]*\).*$/\1/p" |
	    tail -1)
	[ -n "${vdev}" ] || atf_skip "cannot tell the parent of ${ifname}"
}

reattach_body()
{
	mount | grep -q ' on / type nfs' || atf_skip "/ is not on NFS"
	find_devices
	[ "$(sysctl -n vfs.nfs.root.reattach)" = 1 ] ||
	    atf_skip "vfs.nfs.root.reattach is off"
	before=$(sysctl -n vfs.nfs.root.regained)

	# A directory on the root itself, not on a memory file system.
	dir=/var/tmp
	df "${dir}" | tail -1 | grep -q ' /$' || dir=/root
	df "${dir}" | tail -1 | grep -q ' /$' ||
	    atf_skip "no directory on the root to write to"

	echo "detaching ${ifname}, rescanning ${vdev}"
	atf_check -s exit:0 -o match:"answers" \
	    "$(atf_get_srcdir)/h_nfsroot_reattach" "${ifname}" "${vdev}" \
	    virtio "${ifname}" "${dir}" 3

	after=$(sysctl -n vfs.nfs.root.regained)
	[ "${after}" -gt "${before}" ] ||
	    atf_fail "vfs.nfs.root.regained did not count the return"
	atf_check -s exit:0 -o match:"path ${ifname} regained" dmesg
}

reattach_cleanup()
{
	# Should the interface not have come back, bring the device back
	# so that the machine is usable; the root returns by itself then.
	ifname=$(sysctl -n vfs.nfs.root.path 2>/dev/null)
	[ -n "${ifname}" ] || return 0
	ifconfig "${ifname}" >/dev/null 2>&1 && return 0
	for v in $(dmesg | sed -n 's/^.*\(virtio[0-9]*\) at pci.*$/\1/p' |
	    sort -u); do
		drvctl -r -a virtio "${v}" >/dev/null 2>&1
	done
	return 0
}

atf_init_test_cases()
{
	atf_add_test_case reattach
}
