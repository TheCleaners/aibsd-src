#
# SPDX-License-Identifier: BSD-2-Clause
#
# Copyright (c) 2026 The aiBSD contributors.
# All rights reserved.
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
# THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
# ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
# IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
# ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
# FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
# DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
# OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
# HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
# LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
# OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
# SUCH DAMAGE.
#


#
# The GPU drivers as loadable modules on a real kernel: each loads from
# /stand with the DRM modules it requires, registers, and unloads again.
# A driver is only tried when no GPU of its vendor is present (with one,
# loading it would attach and take over the display), and only if its
# module is installed.  Built-in or already loaded drivers are skipped.
#

modloaded()
{
	modstat "$1" 2>/dev/null | awk 'NR > 1 { print $1 }' | grep -qx "$1"
}

# Is there a PCI device of the given vendor (4 hex digits)?
pci_vendor_present()
{
	local d

	for d in /dev/pci[0-9]*; do
		pcictl ${d#/dev/} list -n 2>/dev/null
	done | grep -qi "^[0-9:]*: 0x[0-9a-f]\{4\}$1 "
}

# load_unload module vendor
load_unload()
{
	local d

	d=/stand/$(sysctl -n hw.machine)/$(sysctl -n kern.osrelease)/modules
	modloaded $1 && atf_skip "$1 is built in or already loaded"
	[ -f $d/$1/$1.kmod ] || atf_skip "$1 is not installed"
	pci_vendor_present $2 && atf_skip "a GPU that $1 drives is present"

	atf_check -s exit:0 -o empty -e empty modload $1
	atf_check -s exit:0 -o match:"^$1 +driver +filesys " modstat $1
	atf_check -s exit:0 -o empty -e empty modunload $1
	modloaded $1 && atf_fail "$1 still loaded after modunload"
	return 0
}

atf_test_case amdgpu cleanup
amdgpu_head()
{
	atf_set "descr" "amdgpu loads and unloads as a module"
	atf_set "require.user" "root"
}
amdgpu_body()
{
	load_unload amdgpu 1002
}
amdgpu_cleanup()
{
	modloaded amdgpu && modunload amdgpu || :
}

atf_test_case nouveau cleanup
nouveau_head()
{
	atf_set "descr" "nouveau loads and unloads as a module"
	atf_set "require.user" "root"
}
nouveau_body()
{
	load_unload nouveau 10de
}
nouveau_cleanup()
{
	modloaded nouveau && modunload nouveau || :
}

atf_test_case radeon cleanup
radeon_head()
{
	atf_set "descr" "radeon loads and unloads as a module"
	atf_set "require.user" "root"
}
radeon_body()
{
	load_unload radeon 1002
}
radeon_cleanup()
{
	modloaded radeon && modunload radeon || :
}

#
# A display driver without hardware comes and goes while programs read
# all that sysfs has of it.  What it shows must be right while it is
# there, and gone when it is.
#
atf_test_case sysfs cleanup
sysfs_head()
{
	atf_set "descr" "a driver's devices in sysfs, read while its module" \
	    "is loaded and unloaded"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}
sysfs_body()
{
	local d before card i n

	d=/stand/$(sysctl -n hw.machine)/$(sysctl -n kern.osrelease)/modules
	modloaded vkms && atf_skip "vkms is built in or already loaded"
	[ -f $d/vkms/vkms.kmod ] || atf_skip "vkms is not installed"
	mkdir sys
	atf_check mount_sysfs sysfs "$PWD/sys"
	before=$(ls sys/class/drm 2>/dev/null)

	atf_check modload vkms
	card=$(ls -d sys/devices/faux/vkms/drm/card* | head -n 1)
	[ -n "$card" ] || atf_fail "vkms has no card in sysfs"
	n=${card##*/}
	atf_check -o match:'^DEVTYPE=drm_minor$' \
	    -o match:"^DEVNAME=dri/$n\$" cat $card/uevent
	atf_check -o match:'^[0-9]+x[0-9]+$' \
	    cat sys/class/drm/$n-Virtual-1/modes
	atf_check -o inline:'connected\n' \
	    cat sys/class/drm/$n-Virtual-1/status
	atf_check modunload vkms
	atf_check_equal "$before" "$(ls sys/class/drm 2>/dev/null)"
	[ ! -e sys/devices/faux/vkms ] || atf_fail "vkms is still in sysfs"

	for i in 1 2 3; do
		while [ ! -e stop ]; do
			cat sys/devices/faux/vkms/drm/card*/uevent \
			    sys/devices/faux/vkms/drm/card*/*/* \
			    sys/class/drm/*/uevent 2>/dev/null || :
		done > seen.$i &
	done
	i=0
	while [ $i -lt 30 ]; do
		# Long enough for the readers to be in the midst of it.
		modload vkms && sleep 0.1 && modunload vkms || break
		i=$((i + 1))
	done
	touch stop
	wait
	[ $i -eq 30 ] || atf_fail "vkms did not load and unload"
	# The readers must have met it, or this has shown nothing.
	for i in 1 2 3; do
		n=$(grep -c "^DEVNAME=dri/${card##*/}\$" seen.$i)
		echo "reader $i saw the card $n times"
		[ $n -gt 0 ] || atf_fail "reader $i never saw vkms"
	done
	atf_check_equal "$before" "$(ls sys/class/drm 2>/dev/null)"
	atf_check umount sys
}
sysfs_cleanup()
{
	touch stop
	umount sys 2>/dev/null || :
	modloaded vkms && modunload vkms || :
}

atf_init_test_cases()
{
	atf_add_test_case amdgpu
	atf_add_test_case nouveau
	atf_add_test_case radeon
	atf_add_test_case sysfs
}
