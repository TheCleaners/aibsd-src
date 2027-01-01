#!/bin/sh
#
# Copyright (c) 2027 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

atf_test_case create cleanup
create_head() {
	atf_set "descr" "Creating opens the file that exists below the real root"
	atf_set "require.user" "root"
}

create_body() {
	h_ensure_emul_exists

	dir=$(pwd -P)
	shadow=/emul/linux${dir}
	[ ! -e "${shadow}" ] || atf_skip "${shadow} exists already"

	# Remember the topmost directory that has to be made, for cleanup.
	top=${shadow}
	while [ ! -d "$(dirname "${top}")" ]; do
		top=$(dirname "${top}")
	done
	echo "${shadow}" > shadow
	echo "${top}" > top
	atf_check mkdir -p "${shadow}"

	echo native > there
	atf_check mkdir dir
	atf_check ln -s "${dir}/target" dangling
	atf_check ln -s "${dir}/loop" loop
	atf_check "$(atf_get_srcdir)/h_emulroot"

	# The file that was there got the text, and no second one appeared.
	atf_check -o inline:"linux\n" cat there
	atf_check -s exit:1 test -e "${shadow}/there"

	# A new file still goes below the emulation root.
	atf_check -o inline:"linux\n" cat "${shadow}/new"
	atf_check -s exit:1 test -e new

	# Nothing below the emulation root stands in front of the real names.
	atf_check -s exit:1 test -e "${shadow}/dir"
	atf_check -o inline:"linux\n" cat target
	atf_check -s exit:1 test -h "${shadow}/dangling"
	atf_check -s exit:1 test -e "${shadow}/dangling"
	atf_check -s exit:1 test -e "${shadow}/loop"
}

create_cleanup() {
	[ -s shadow ] && [ -s top ] || return 0
	d=$(cat shadow)
	top=$(cat top)
	rm -f "${d}/there" "${d}/new" "${d}/dir" "${d}/dangling" "${d}/loop"
	while rmdir "${d}" && [ "${d}" != "${top}" ]; do
		d=$(dirname "${d}")
	done
}

atf_init_test_cases() {
	atf_add_test_case create
}
