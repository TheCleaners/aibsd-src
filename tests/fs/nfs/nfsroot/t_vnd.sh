# $NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors.
#
# SPDX-License-Identifier: BSD-2-Clause
#

# vnd(4) on a file on NFS: vnd sends its I/O straight to the file
# system's strategy routine, and raw access to the vnd device makes that
# raw (B_PHYS) and asynchronous, which NFS must take.  PR kern/58760.  Needs a writable
# directory on NFS: the test's own if it is there, else one under
# /var/tmp on an NFS root; skipped otherwise.

# fstype dir: the type of the file system dir is on.
fstype()
{
	df -G "$1" 2>/dev/null |
	    sed -n 's/^[[:space:]]*\([a-z0-9]*\) fstype[[:space:]].*/\1/p'
}

# A directory on NFS for the image, in nfsdir; skips if none.
find_nfsdir()
{
	if [ "$(fstype .)" = nfs ]; then
		nfsdir=$(pwd)
		return
	fi
	if [ "$(fstype /var/tmp)" = nfs ]; then
		nfsdir=$(mktemp -d /var/tmp/t_vnd.XXXXXX) ||
		    atf_fail "cannot make a directory under /var/tmp"
		echo "${nfsdir}" > ./nfsdir
		return
	fi
	atf_skip "no writable directory on NFS"
}

# A vnd unit not in use, in unit; skips if none.
find_unit()
{
	for n in 0 1 2 3; do
		if vndconfig -l vnd${n} 2>/dev/null | grep -q "not in use"; then
			unit=vnd${n}
			echo "${unit}" > ./unit
			return
		fi
	done
	atf_skip "no free vnd unit"
}

atf_test_case raw cleanup
raw_head()
{
	atf_set "descr" "Raw reads and writes through vnd(4) on a file on" \
	    "NFS reach the file intact, and a file system made on it holds"
	atf_set "require.user" "root"
	atf_set "timeout" "300"
}

raw_body()
{
	find_nfsdir
	find_unit
	part=$(printf "\\$(printf %o $((97 + $(sysctl -n kern.rawpartition))))")

	atf_check -o ignore -e ignore \
	    dd if=/dev/zero of="${nfsdir}/image" bs=64k count=64
	atf_check vndconfig -c "${unit}" "${nfsdir}/image"

	# Raw writes and reads: B_PHYS, asynchronous below vnd.
	atf_check -o ignore -e ignore \
	    dd if=/dev/urandom of=./pattern bs=64k count=16
	atf_check -o ignore -e ignore \
	    dd if=./pattern of=/dev/r${unit}${part} bs=64k
	atf_check -o ignore -e ignore \
	    dd if=/dev/r${unit}${part} of=./back bs=64k count=16
	atf_check cmp ./pattern ./back

	# The file underneath has the same bytes once vnd is gone.
	atf_check vndconfig -u "${unit}"
	atf_check -o ignore -e ignore \
	    dd if="${nfsdir}/image" of=./file bs=64k count=16
	atf_check cmp ./pattern ./file

	# A file system made and used through it (newfs writes raw).
	atf_check vndconfig -c "${unit}" "${nfsdir}/image"
	atf_check -o ignore newfs -I /dev/r${unit}${part}
	mkdir ./mnt
	atf_check mount /dev/${unit}${part} ./mnt
	atf_check cp ./pattern ./mnt/pattern
	atf_check umount ./mnt
	atf_check -o ignore fsck_ffs -n -f /dev/r${unit}${part}
	atf_check mount -r /dev/${unit}${part} ./mnt
	atf_check cmp ./pattern ./mnt/pattern
	atf_check umount ./mnt
	atf_check vndconfig -u "${unit}"
}

raw_cleanup()
{
	[ -d ./mnt ] && umount ./mnt 2>/dev/null
	[ -f ./unit ] && vndconfig -u "$(cat ./unit)" 2>/dev/null
	if [ -f ./nfsdir ]; then
		d=$(cat ./nfsdir)
		case "${d}" in
		/var/tmp/t_vnd.*)	rm -rf "${d}" ;;
		esac
	fi
	true
}

atf_init_test_cases()
{
	atf_add_test_case raw
}
