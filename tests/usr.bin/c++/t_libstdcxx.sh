# $NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#
# Parts of libstdc++ that need something from the build of the system:
# a header, a library or an object that is not there by itself.

# try standard source [flags]: compile, run, and expect "ok".
try()
{
	local std="$1" src="$2"

	shift 2
	if ! echo __GNUC__ | c++ -E -x c++ - | grep -q '^1[6-9]'; then
		atf_skip "for the libstdc++ of GCC 16 and later"
	fi
	atf_check -s exit:0 -o ignore -e ignore \
	    c++ -std=$std -g -o prog $src "$@"
	atf_check -s exit:0 -o inline:"ok\n" -e empty ./prog
}

newcase()
{
	eval "atf_test_case $1
	$1_head() {
		atf_set descr '$2'
		atf_set require.progs c++
		atf_set timeout 600
	}"
}

newcase module_std "import std"
module_std_body()
{
	cat > t.cc <<-'END'
	import std;
	int
	main()
	{
		std::vector<int> v{3, 1, 2};

		std::ranges::sort(v);
		if (std::format("{}", v) == "[1, 2, 3]")
			std::println("ok");
	}
	END
	try gnu++23 t.cc -fmodules --compile-std-module
}

newcase module_std_compat "import std.compat, with the C names"
module_std_compat_body()
{
	cat > t.cc <<-'END'
	import std.compat;
	int
	main()
	{
		uint32_t x = 7;

		if (::strlen("four") == 4 && x == 7)
			::puts("ok");
	}
	END
	try gnu++23 t.cc -fmodules --compile-std-module
}

newcase stdatomic "<stdatomic.h> in C++23"
stdatomic_body()
{
	cat > t.cc <<-'END'
	#include <stdatomic.h>
	#include <stdio.h>
	_Atomic(int) a;
	int
	main()
	{
		atomic_fetch_add_explicit(&a, 2, memory_order_relaxed);
		if (atomic_load(&a) == 2)
			puts("ok");
	}
	END
	try gnu++23 t.cc
}

newcase stdbit "<stdbit.h> and <stdckdint.h> in C++26"
stdbit_body()
{
	cat > t.cc <<-'END'
	#include <stdbit.h>
	#include <stdckdint.h>
	#include <stdio.h>
	int
	main()
	{
		int r;

		if (stdc_count_ones(7u) == 3 &&
		    __gnu_cxx::stdc_bit_width_uc(8) == 4 &&
		    ckd_add(&r, __INT_MAX__, 1) && !ckd_mul(&r, 6, 7) &&
		    r == 42)
			puts("ok");
	}
	END
	try gnu++26 t.cc
}

newcase cmath_first "<cmath> before <math.h> and <cstdlib> before <stdlib.h>"
cmath_first_body()
{
	cat > t.cc <<-'END'
	#include <cmath>
	#include <cstdlib>
	#include <math.h>
	#include <stdlib.h>
	#include <stdio.h>
	int
	main()
	{
		double zero = 0;

		if (isnan(zero / zero) && isinf(1 / zero) && signbit(-zero) &&
		    abs(-2.5) == 2.5)
			puts("ok");
	}
	END
	try gnu++17 t.cc
}

# Each library has its own idea of whether there are threads; the first one
# that asks must not keep the others from finding out.
newcase call_once_two_libs "std::call_once in two shared libraries"
call_once_two_libs_body()
{
	cat > l.cc <<-'END'
	#include <mutex>
	int
	NAME()
	{
		static std::once_flag f;
		int n = 0;

		std::call_once(f, [&]{ n = 1; });
		return n;
	}
	END
	cat > t.cc <<-'END'
	#include <stdio.h>
	int one(), two();
	int
	main()
	{
		if (one() + two() == 2)
			puts("ok");
	}
	END
	local n
	for n in one two; do
		atf_check -s exit:0 -o ignore -e ignore \
		    c++ -fPIC -shared -DNAME=$n -o lib$n.so l.cc -pthread
	done
	try gnu++17 t.cc -L. -Wl,-rpath,"$(pwd)" -lone -ltwo -pthread
}

newcase c_wrappers "<complex.h>, <fenv.h> and <tgmath.h> give the C++ names"
c_wrappers_body()
{
	cat > t.cc <<-'END'
	#include <complex.h>
	#include <fenv.h>
	#include <tgmath.h>
	#include <stdio.h>
	int
	main()
	{
		std::complex<double> i(0, 1);
		float two = 2.0f;

		fesetround(FE_UPWARD);
		int up = std::fegetround() == FE_UPWARD;
		fesetround(FE_TONEAREST);
		if (up && (i * i).real() == -1 &&
		    sizeof(std::sqrt(two)) == sizeof(float))
			puts("ok");
	}
	END
	try gnu++17 t.cc
}

newcase from_chars "std::from_chars for floating point"
from_chars_body()
{
	cat > t.cc <<-'END'
	#include <charconv>
	#include <stdio.h>
	int
	main()
	{
		const char s[] = "2.5";
		float f; double d; long double l;

		std::from_chars(s, s + 3, f);
		std::from_chars(s, s + 3, d);
		std::from_chars(s, s + 3, l);
		if (f == 2.5f && d == 2.5 && l == 2.5L)
			puts("ok");
	}
	END
	try gnu++17 t.cc
	# The version that programs have been linked with all along.
	atf_check -s exit:0 -o match:"from_chars.*GLIBCXX_3\.4\.30" -e empty \
	    nm -D prog
}

newcase stacktrace "std::stacktrace, with names"
stacktrace_body()
{
	cat > t.cc <<-'END'
	#include <stacktrace>
	#include <stdio.h>
	[[gnu::noinline]] std::stacktrace
	find_me()
	{
		return std::stacktrace::current();
	}
	int
	main()
	{
		auto st = find_me();

		if (!st.empty() &&
		    st[0].description().find("find_me") != std::string::npos)
			puts("ok");
		else
			puts(std::to_string(st).c_str());
	}
	END
	try gnu++23 t.cc -lstdc++exp
}

newcase text_encoding "std::text_encoding and std::locale::encoding()"
text_encoding_body()
{
	cat > t.cc <<-'END'
	#include <locale>
	#include <text_encoding>
	#include <stdio.h>
	int
	main()
	{
		std::locale l("en_US.UTF-8");

		if (l.encoding() == std::text_encoding::UTF8 &&
		    std::text_encoding::environment() ==
		    std::text_encoding::UTF8)
			puts("ok");
	}
	END
	export LC_ALL=en_US.UTF-8
	try gnu++26 t.cc -lstdc++exp
}

newcase contracts "a violated contract calls the handler"
contracts_body()
{
	cat > t.cc <<-'END'
	#include <contracts>
	#include <stdio.h>
	#include <stdlib.h>
	int f(int x) pre(x > 0) { return x; }
	void
	handle_contract_violation(const std::contracts::contract_violation &)
	{
		puts("ok");
		exit(0);
	}
	int
	main(int argc, char **)
	{
		return f(argc - 1);
	}
	END
	try gnu++26 t.cc -fcontracts -lstdc++exp
}

atf_init_test_cases()
{
	atf_add_test_case module_std
	atf_add_test_case module_std_compat
	atf_add_test_case stdatomic
	atf_add_test_case stdbit
	atf_add_test_case cmath_first
	atf_add_test_case c_wrappers
	atf_add_test_case call_once_two_libs
	atf_add_test_case from_chars
	atf_add_test_case stacktrace
	atf_add_test_case text_encoding
	atf_add_test_case contracts
}
