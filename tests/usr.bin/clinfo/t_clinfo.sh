#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
# SPDX-License-Identifier: BSD-2-Clause
#

driver=libh_cldriver.so.1

setup()
{
	lib=$(atf_get_srcdir)/$driver
	[ -f "$lib" ] || atf_skip "no shared libraries"
	mkdir vendors
	echo "$lib" > vendors/test.icd
	OCL_ICD_VENDORS=$PWD/vendors/; export OCL_ICD_VENDORS
	unset OCL_ICD_FILENAMES OPENCL_LAYERS
}

has()
{
	atf_check -s exit:0 -o ignore grep -E -e "$1" out
}

atf_test_case none
none_head()
{
	atf_set descr "No driver is installed"
	atf_set require.progs clinfo
}
none_body()
{
	mkdir vendors
	export OCL_ICD_VENDORS=$PWD/vendors/
	unset OCL_ICD_FILENAMES
	atf_check -o match:'^Platforms +0$' clinfo
	atf_check clinfo -l
}

atf_test_case list
list_head()
{
	atf_set descr "clinfo -l names platforms and devices"
	atf_set require.progs clinfo
}
list_body()
{
	setup
	printf 'Platform 0: Test platform\n  Device 0: Test device\n' > want
	atf_check -o file:want clinfo -l
}

atf_test_case properties
properties_head()
{
	atf_set descr "The kinds of properties, and those a driver lacks"
	atf_set require.progs clinfo
}
properties_body()
{
	setup
	atf_check -o save:out clinfo
	has '^Platforms +1$'
	has '^Platform +Test platform$'
	has '^Vendor +Nobody\?\[2J$'		# no escape sequences
	has '^Extensions +cl_khr_icd$'
	has '^ +cl_test_two$'
	has '^Devices +1$'
	has '^  Type +GPU, 0x100000$'
	has '^  Compute units +7$'
	has '^  Highest clock +1234 MHz$'
	has '^  Available +yes$'
	has '^  Images +no$'
	has '^  Global memory +6442450944 \(6\.0GB?\)$'
	has '^  Work group size +256$'
	has '^  Work item sizes +64 x 32 x 16$'
	has '^  Local memory +\(error -5\)$'
	atf_check -s exit:1 grep Samplers out
}

atf_test_case devices
devices_head()
{
	atf_set descr "A platform without devices, and one with an error"
	atf_set require.progs clinfo
}
devices_body()
{
	setup
	export H_CLDRIVER=nodevice
	atf_check -o match:'^Devices +0$' clinfo
	atf_check -o inline:'Platform 0: Test platform\n' clinfo -l
	export H_CLDRIVER=broken
	atf_check -s exit:1 -o ignore -e match:'clGetDeviceIDs: error -6' \
	    clinfo -l
}

atf_init_test_cases()
{
	atf_add_test_case none
	atf_add_test_case list
	atf_add_test_case properties
	atf_add_test_case devices
}
