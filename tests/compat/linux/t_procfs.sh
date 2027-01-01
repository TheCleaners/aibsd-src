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

atf_init_test_cases() {
	atf_add_test_case zombie
	atf_add_test_case held
	atf_add_test_case procfs
	atf_add_test_case self_exec
}
