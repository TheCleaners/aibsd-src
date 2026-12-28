#!/bin/sh
#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
# SPDX-License-Identifier: BSD-2-Clause
#
# Computing on an AMD GPU with ROCm.  The programs compare all results
# with the CPU's.

xbin=/usr/X11R7/bin

# Skips the test on a machine without a GPU that ROCm can use.  If there
# is one, rocminfo must work.
require_gpu()
{
	if ! (: < /dev/kfd) 2>/dev/null; then
		atf_skip "/dev/kfd cannot be opened: no AMD GPU, or no permission"
	fi
	atf_check -o save:agents $xbin/rocminfo
	if ! grep -q '^ *Name: *gfx' agents; then
		atf_skip "no GPU that ROCm can use"
	fi
}

passes()
{
	if ! "$@" > out 2>&1; then
		cat out
		atf_fail "$* failed"
	fi
	cat out
}

atf_test_case hsa
hsa_head()
{
	atf_set descr "The HSA runtime: a queue, a packet, copies by the GPU"
	atf_set require.progs $xbin/rocminfo
}
hsa_body()
{
	require_gpu
	passes "$(atf_get_srcdir)/h_hsa"
}

atf_test_case hip
hip_head()
{
	atf_set descr "A HIP program, compiled here with hipcc"
	atf_set require.progs $xbin/rocminfo $xbin/hipcc clang++
}
hip_body()
{
	require_gpu
	passes $xbin/hipcc -o h_hip "$(atf_get_srcdir)/h_hip.hip"
	passes ./h_hip
}

atf_test_case hip_clang
hip_clang_head()
{
	atf_set descr "A HIP program, compiled with clang++ alone"
	atf_set require.progs $xbin/rocminfo clang++
}
hip_clang_body()
{
	require_gpu
	arch=$(sed -n 's/^ *Name: *\(gfx[0-9a-f]*\) *$/\1/p' agents |
	    head -n 1)
	passes clang++ -O2 --offload-arch=$arch -o h_hip \
	    "$(atf_get_srcdir)/h_hip.hip"
	passes ./h_hip vadd shared
}

atf_test_case hiprtc
hiprtc_head()
{
	atf_set descr "A HIP kernel compiled at run time by libhiprtc"
	atf_set require.progs $xbin/rocminfo
}
hiprtc_body()
{
	require_gpu
	passes "$(atf_get_srcdir)/h_hiprtc"
}

atf_test_case opencl
opencl_head()
{
	atf_set descr "OpenCL kernels, by AMD's driver under libOpenCL"
	atf_set require.progs $xbin/rocminfo
}
opencl_body()
{
	require_gpu
	passes "$(atf_get_srcdir)/h_opencl" AMD
}

atf_init_test_cases()
{
	atf_add_test_case hsa
	atf_add_test_case hip
	atf_add_test_case hip_clang
	atf_add_test_case hiprtc
	atf_add_test_case opencl
}
