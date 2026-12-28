#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
# SPDX-License-Identifier: BSD-2-Clause
#
# What clang's driver does for HIP on this system.  No GPU is needed, nor
# the HIP runtime: a sysroot with files of the right names stands for it.

setup()
{
	r=$PWD/root/usr/X11R7
	mkdir -p $r/lib $r/include $r/share/hip $r/amdgcn/bitcode \
	    root/usr/include
	printf 'HIP_VERSION_MAJOR=7\nHIP_VERSION_MINOR=2\nHIP_VERSION_PATCH=0\n' \
	    > $r/share/hip/version
	for f in ocml ockl opencl hip oclc_abi_version_600 \
	    oclc_isa_version_1036; do
		: > $r/amdgcn/bitcode/$f.bc
	done
	for f in finite_only unsafe_math wavefrontsize64 daz_opt \
	    correctly_rounded_sqrt; do
		: > $r/amdgcn/bitcode/oclc_${f}_on.bc
		: > $r/amdgcn/bitcode/oclc_${f}_off.bc
	done
	cat > a.hip <<EOF
__attribute__((device)) int g;
int main(void) { return 0; }
EOF
	unset ROCM_PATH HIP_PATH HIP_DEVICE_LIB_PATH
}

# commands args...: the commands clang would run, a word a line, to out
commands()
{
	atf_check -e save:err clang++ "$@" -###
	grep '^ "' err | tr ' ' '\n' | tr -d '"' > out
}

atf_test_case found
found_head()
{
	atf_set descr "HIP is found under /usr/X11R7 without --rocm-path"
	atf_set require.progs clang++
}
found_body()
{
	setup
	atf_check -o ignore \
	    -e match:'^Found HIP installation: .*/usr/X11R7, version 7\.2\.0' \
	    clang++ --sysroot=$PWD/root -v
}

atf_test_case includes
includes_head()
{
	atf_set descr "The host half of a compilation has HIP's headers too"
	atf_set require.progs clang++
}
includes_body()
{
	setup
	commands --sysroot=$PWD/root -x hip --offload-arch=gfx1036 -c a.hip
	# Once for the GPU, once for the host.
	atf_check -o inline:'2\n' \
	    grep -c -x __clang_hip_runtime_wrapper.h out
	atf_check -o inline:'2\n' grep -c '/include/cuda_wrappers$' out
	atf_check -o inline:'2\n' grep -c -x "$r/include" out
}

atf_test_case runtime
runtime_head()
{
	atf_set descr "Programs link the HIP runtime and find it when run"
	atf_set require.progs clang++
}
runtime_body()
{
	setup
	commands --sysroot=$PWD/root -x hip --offload-arch=gfx1036 a.hip
	atf_check -o ignore grep -x -e -lamdhip64 out
	atf_check -o ignore grep -x -e "-L$r/lib" out
	atf_check -o match:'^/usr/X11R7/lib$' grep -A1 -x -e -rpath out

	commands --sysroot=$PWD/root -x hip --offload-arch=gfx1036 \
	    -no-hip-rt a.hip
	atf_check -s exit:1 grep -x -e -lamdhip64 out

	commands --sysroot=$PWD/root -x hip --offload-arch=gfx1036 \
	    -fno-rtlib-add-rpath a.hip
	atf_check -s exit:1 grep -x -e -rpath out

	# Not in what is not HIP.
	echo 'int main(void) { return 0; }' > b.cc
	commands --sysroot=$PWD/root b.cc
	atf_check -s exit:1 grep -x -e -lamdhip64 -e -rpath out
}

atf_test_case bundle
bundle_head()
{
	atf_set descr "GPU code is bundled for a host of a three-part triple"
	atf_set require.progs clang++ clang-linker-wrapper \
	    clang-offload-bundler objdump
}
bundle_body()
{
	setup
	atf_check -e ignore clang++ -x hip --offload-arch=gfx1036 \
	    -nogpulib -nogpuinc -nohipwrapperinc -c a.hip
	atf_check -o match:hip_fatbin objdump -h a.o
}

atf_init_test_cases()
{
	atf_add_test_case found
	atf_add_test_case includes
	atf_add_test_case runtime
	atf_add_test_case bundle
}
