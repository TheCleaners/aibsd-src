#	$NetBSD$
#
# Copyright (c) 2027 The aiBSD contributors.
# SPDX-License-Identifier: BSD-2-Clause
#
# OpenMP with clang: libomp on the CPU, and offloading with libomptarget to
# the host, and built (not run) for an AMD GPU.

# program NAME: compile NAME.c with -fopenmp
program()
{
	atf_check -e ignore clang -O2 -fopenmp -o $1 $1.c
	atf_check -o match:'NEEDED.*libomp\.so' readelf -d $1
}

write_procs()
{
	cat > procs.c <<EOF
#include <omp.h>
#include <stdio.h>

int
main(void)
{
	printf("%d\n", omp_get_num_procs());
	return 0;
}
EOF
}

atf_test_case parallel
parallel_head()
{
	atf_set descr "A parallel loop with a reduction runs on the asked threads"
	atf_set require.progs clang
}
parallel_body()
{
	cat > sum.c <<EOF
#include <omp.h>
#include <stdio.h>

int
main(void)
{
	long sum = 0;
	int n = 0;

#pragma omp parallel reduction(+:sum, n)
	{
		n++;
#pragma omp for schedule(dynamic, 1000)
		for (long i = 1; i <= 1000000; i++)
			sum += i;
	}
	printf("%d %ld\n", n, sum);
	return 0;
}
EOF
	program sum
	atf_check -o inline:'4 500000500000\n' env OMP_NUM_THREADS=4 ./sum
	atf_check -o inline:'1 500000500000\n' env OMP_NUM_THREADS=1 ./sum
}

atf_test_case tasks
tasks_head()
{
	atf_set descr "Tasks, critical sections and nested parallelism"
	atf_set require.progs clang
}
tasks_body()
{
	cat > tasks.c <<EOF
#include <omp.h>
#include <stdio.h>

static long
fib(int n)
{
	long a, b;

	if (n < 2)
		return n;
#pragma omp task shared(a) if (n > 12)
	a = fib(n - 1);
	b = fib(n - 2);
#pragma omp taskwait
	return a + b;
}

int
main(void)
{
	long f = 0;
	int inner = 0;

#pragma omp parallel
#pragma omp single
	f = fib(25);

	omp_set_max_active_levels(2);
#pragma omp parallel num_threads(2)
#pragma omp parallel num_threads(3)
#pragma omp critical
	inner++;

	printf("%ld %d\n", f, inner);
	return 0;
}
EOF
	program tasks
	atf_check -o inline:'75025 6\n' env OMP_NUM_THREADS=4 ./tasks
}

atf_test_case procs
procs_head()
{
	atf_set descr "The processors are the CPUs the program may run on"
	atf_set require.progs clang
}
procs_body()
{
	write_procs
	program procs
	atf_check -o inline:"$(sysctl -n hw.ncpuonline)\n" ./procs
}

atf_test_case affinity
affinity_head()
{
	atf_set descr "A restricted affinity is honoured"
	atf_set require.progs clang schedctl
	atf_set require.user root
}
affinity_body()
{
	[ $(sysctl -n hw.ncpuonline) -ge 2 ] || atf_skip "needs two CPUs"
	write_procs
	program procs
	atf_check -o inline:'1\n' schedctl -A 0 ./procs
}

atf_test_case binding
binding_head()
{
	atf_set descr "Threads can be bound to places"
	atf_set require.progs clang
}
binding_body()
{
	cat > bind.c <<EOF
#include <omp.h>
#include <sched.h>
#include <stdio.h>

int
main(void)
{
	int bad = 0;

#pragma omp parallel num_threads(2) reduction(+:bad)
	{
		cpu_set_t set;

		if (omp_get_place_num() < 0 ||
		    sched_getaffinity(0, sizeof(set), &set) != 0 ||
		    CPU_COUNT(&set) != 1)
			bad++;
	}
	printf("%d\n", bad);
	return 0;
}
EOF
	program bind
	atf_check -o inline:'0\n' \
	    env OMP_PLACES=threads OMP_PROC_BIND=close ./bind
}

write_target()
{
	cat > target.c <<EOF
#include <omp.h>
#include <stdio.h>

int
main(void)
{
	long sum = 0;
	int host = 1;

#pragma omp target teams distribute parallel for reduction(+:sum) map(from:host)
	for (int i = 0; i < 1000; i++) {
		if (i == 0)
			host = omp_is_initial_device();
		sum += i;
	}
	printf("%ld %s\n", sum, host ? "host" : "device");
	return 0;
}
EOF
}

atf_test_case offload_host
offload_host_head()
{
	atf_set descr "A target region runs on libomptarget's host device"
	atf_set require.progs clang
}
offload_host_body()
{
	[ -e /usr/lib/libomptarget.so ] || atf_skip "no offloading runtime"
	write_target
	atf_check -e ignore clang -O2 -fopenmp \
	    -fopenmp-targets=$(clang -dumpmachine) -o target target.c
	atf_check -o match:'NEEDED.*libomptarget\.so' readelf -d target
	atf_check -o inline:'499500 device\n' \
	    env OMP_TARGET_OFFLOAD=mandatory ./target
}

atf_test_case offload_amdgpu_build
offload_amdgpu_build_head()
{
	atf_set descr "A program with an AMD GPU image builds"
	atf_set require.progs clang
}
offload_amdgpu_build_body()
{
	[ -e /usr/lib/libomptarget.so ] || atf_skip "no offloading runtime"
	[ -d /usr/X11R7/amdgcn/bitcode ] || atf_skip "no ROCm device libraries"
	write_target
	atf_check -e ignore clang -O2 -fopenmp --offload-arch=gfx1036 \
	    -o target target.c
	atf_check -o match:'gfx1036' \
	    /usr/lib/llvm-23/bin/llvm-objdump --offloading target
}

atf_init_test_cases()
{
	atf_add_test_case parallel
	atf_add_test_case tasks
	atf_add_test_case procs
	atf_add_test_case affinity
	atf_add_test_case binding
	atf_add_test_case offload_host
	atf_add_test_case offload_amdgpu_build
}
