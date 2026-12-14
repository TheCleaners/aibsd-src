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
# DTrace end to end on the running kernel: its modules load from
# /stand, fbt finds the kernel's and the modules' functions, argument
# types come from the CTF the build wrote (typedefs included), and D
# programs can use those types.  Skipped if the DTrace modules are not
# installed; a module that is installed but does not load fails.
#

modloaded()
{
	modstat "$1" 2>/dev/null | awk 'NR > 1 { print $1 }' | grep -qx "$1"
}

# Load the DTrace modules (modload pulls in solaris, zlib and cyclic).
dtrace_setup()
{
	local d m

	d=/stand/$(sysctl -n hw.machine)/$(sysctl -n kern.osrelease)/modules
	for m in dtrace dtrace_fbt dtrace_sdt dtrace_syscall dtrace_profile; do
		modloaded $m && continue
		[ -f $d/$m/$m.kmod ] || atf_skip "$m is not installed"
		atf_check -s exit:0 -o empty -e empty modload $m
	done
}

# Run cat(1) in a loop to give the sys_read probe a caller.  The loop's
# pid is kept in a file so that the cleanup can stop it too.
busy_start()
{
	( while :; do cat /etc/services >/dev/null; done ) &
	echo $! >busy.pid
}

busy_stop()
{
	[ -f busy.pid ] || return 0
	kill $(cat busy.pid) 2>/dev/null
	rm -f busy.pid
}

atf_test_case providers
providers_head()
{
	atf_set "descr" "The DTrace modules load and register their providers"
	atf_set "require.user" "root"
	atf_set "require.progs" "dtrace"
}
providers_body()
{
	dtrace_setup
	atf_check -s exit:0 -o save:probes -e empty dtrace -l
	for p in dtrace fbt sdt syscall profile; do
		awk '{ print $2 }' probes | grep -qx $p ||
		    atf_fail "no $p probes"
	done
	n=$(awk '$2 == "fbt"' probes | wc -l)
	[ "$n" -gt 1000 ] || atf_fail "only $n fbt probes"
}

atf_test_case fbt_types
fbt_types_head()
{
	atf_set "descr" "fbt argument types come from the kernel's CTF"
	atf_set "require.user" "root"
	atf_set "require.progs" "dtrace"
}
fbt_types_body()
{
	dtrace_setup

	atf_check -s exit:0 -o save:out -e empty \
	    dtrace -lv -n fbt:netbsd:vn_open:entry
	atf_check -o match:'args\[0\]: struct vnode \*$' cat out
	atf_check -o match:'args\[1\]: struct pathbuf \*$' cat out

	# Typedefs: the type names alone must compile as D types.
	atf_check -s exit:0 -o save:out -e empty \
	    dtrace -lv -n fbt:netbsd:uvm_fault_internal:entry
	atf_check -o match:'args\[1\]: vaddr_t$' cat out
	atf_check -o match:'args\[2\]: vm_prot_t$' cat out
	atf_check -s exit:1 -o empty -e empty grep -F '(unknown)' out
}

atf_test_case module_types
module_types_head()
{
	atf_set "descr" "Types defined in a loaded module are found"
	atf_set "require.user" "root"
	atf_set "require.progs" "dtrace"
}
module_types_body()
{
	dtrace_setup

	# nvlist_t is defined in the solaris module, not the kernel.
	atf_check -s exit:0 -o match:'^[1-9][0-9]*$' -e empty \
	    dtrace -qn 'BEGIN { printf("%d\n", sizeof (solaris`nvlist_t)); exit(0); }'
	atf_check -s exit:0 -o save:out -e empty dtrace -lv -m solaris
	atf_check -o match:'args\[0\]: nvlist_t \*$' cat out
	atf_check -s exit:1 -o empty -e empty grep -F '(unknown)' out
}

atf_test_case kernel_globals
kernel_globals_head()
{
	atf_set "descr" "Kernel variables have their types and values"
	atf_set "require.user" "root"
	atf_set "require.progs" "dtrace"
}
kernel_globals_body()
{
	dtrace_setup

	# The kernel's CTF follows its own symbol order, not the sorted
	# order of /dev/ksyms; a mismatch gives wrong types or none.
	atf_check -s exit:0 \
	    -o match:"^$(sysctl -n kern.maxproc) $(sysctl -n hw.ncpu)\$" \
	    -e empty dtrace -qn \
	    'BEGIN { printf("%d %d\n", `maxproc, `ncpu); exit(0); }'
	atf_check -s exit:0 -o match:'^int ' -e empty dtrace -qn \
	    'BEGIN { print(`hz); exit(0); }'

	# A module's addresses still have names, and a module symbol named
	# like a kernel symbol (solaris has its own vn_open) does not hide it.
	atf_check -s exit:0 -o match:'`ace_trivial$' -e empty dtrace -qn \
	    'BEGIN { printf("%a\n", (uintptr_t)&solaris`ace_trivial); exit(0); }'
	atf_check -s exit:0 -o match:'^netbsd`vn_open$' -e empty dtrace -qn \
	    'BEGIN { printf("%a\n", (uintptr_t)&`vn_open); exit(0); }'
}

atf_test_case fbt_args cleanup
fbt_args_head()
{
	atf_set "descr" "D programs read fbt arguments through their types"
	atf_set "require.user" "root"
	atf_set "require.progs" "dtrace"
}
fbt_args_body()
{
	dtrace_setup
	case $(sysctl -n hw.byteorder) in
	1234)	half=le;;
	*)	half=be;;
	esac

	busy_start
	atf_check -s exit:0 -o save:out -e empty dtrace -q -n "
	    fbt::sys_read:entry /execname == \"cat\"/ {
		printf(\"fd=%d nbyte=%d\\n\", args[1]->fd.$half.datum,
		    args[1]->nbyte.$half.datum);
		exit(0);
	    }
	    /* An argument whose type is a typedef (vaddr_t). */
	    fbt::uvm_fault_internal:entry { this->va = args[1]; }
	    tick-20s { exit(1); }"
	busy_stop
	atf_check -o match:'^fd=[0-9]+ nbyte=[1-9][0-9]*$' cat out
}
fbt_args_cleanup()
{
	busy_stop
}

atf_test_case fbt_return
fbt_return_head()
{
	atf_set "descr" "An fbt return probe gets the offset of the return" \
	    "in its function (arg0) and the value returned (arg1)"
	atf_set "require.user" "root"
	atf_set "require.progs" "dtrace"
}
fbt_return_body()
{
	dtrace_setup
	# open(2) of a missing file: sys_open returns ENOENT.  The
	# offset is in bytes, so a multiple of 4 on every port with
	# fixed-size instructions; x86's are not, and its check is the
	# value alone.
	atf_check -s exit:0 -o save:out -e ignore dtrace -q -n '
	    fbt::sys_open:return /pid == $target && arg1 != 0/ {
		printf("off=%d mod4=%d rv=%d\n", arg0, arg0 % 4, arg1);
	    }' -c "cat /nonexistent/file"
	case $(uname -m) in
	amd64|i386)	atf_check -o match:'^off=[1-9][0-9]* mod4=[0-3] rv=2$' \
			    cat out;;
	*)		atf_check -o match:'^off=[1-9][0-9]* mod4=0 rv=2$' cat out;;
	esac
}

atf_test_case fbt_unsafe
fbt_unsafe_head()
{
	atf_set "descr" "fbt puts no probes on the exception vectors or" \
	    "the context switch, where a breakpoint recurses or fires" \
	    "with the interrupted state unsaved"
	atf_set "require.user" "root"
	atf_set "require.progs" "dtrace"
}
fbt_unsafe_body()
{
	case $(uname -p) in
	aarch64*)	;;
	*)		atf_skip "the functions checked are aarch64's";;
	esac
	dtrace_setup
	atf_check -s exit:0 -o save:probes -e empty dtrace -l -P fbt
	atf_check -s exit:1 -o empty -e empty awk '
	    $5 == "entry" && ($4 ~ /^el[01]/ || $4 == "cpu_switchto") {
		print; bad = 1
	    }
	    END { exit !bad }' probes
	# The rule that keeps them out still admits big C frames:
	# uvm_fault_internal's starts with "sub sp, sp, #imm" (checked,
	# for a compiler may one day give it another prologue).
	atf_check -s exit:0 -o save:insn -e empty dtrace -q -n '
	    BEGIN {
		printf("%x\n", *(uint32_t *)&`uvm_fault_internal);
		exit(0);
	    }'
	case $(cat insn) in
	d1[0-3]?????)
		atf_check -s exit:0 -o ignore -e empty grep -E \
		    '[[:space:]]uvm_fault_internal[[:space:]]+entry$' probes;;
	*)	echo "uvm_fault_internal starts with $(cat insn), not" \
		    "sub sp: the sub-sp rule is not exercised";;
	esac
}

atf_test_case fbt_no_cold
fbt_no_cold_head()
{
	atf_set "descr" "No kernel or module function has a .cold part," \
	    "whose branch fbt would take for a return (core change 103)"
	atf_set "require.user" "root"
	atf_set "require.progs" "nm"
}
fbt_no_cold_body()
{
	case $(uname -p) in
	aarch64*)	;;
	*)		atf_skip "fbt's return search is checked on aarch64";;
	esac
	atf_check -s exit:0 -o save:syms -e ignore nm /dev/ksyms
	atf_check -s exit:1 -o empty -e empty grep -F '.cold' syms
}

atf_test_case print_struct cleanup
print_struct_head()
{
	atf_set "descr" "print() shows a whole structure from its type"
	atf_set "require.user" "root"
	atf_set "require.progs" "dtrace"
}
print_struct_body()
{
	dtrace_setup

	busy_start
	atf_check -s exit:0 -o save:out -e empty dtrace -q -n '
	    fbt::sys_read:entry /execname == "cat"/ {
		print(*args[1]);
		exit(0);
	    }
	    tick-20s { exit(1); }'
	busy_stop
	atf_check -o match:'^struct sys_read_args \{' cat out
	atf_check -o match:'int datum = ' cat out
}
print_struct_cleanup()
{
	busy_stop
}

atf_init_test_cases()
{
	atf_add_test_case providers
	atf_add_test_case fbt_types
	atf_add_test_case module_types
	atf_add_test_case kernel_globals
	atf_add_test_case fbt_args
	atf_add_test_case fbt_return
	atf_add_test_case fbt_unsafe
	atf_add_test_case fbt_no_cold
	atf_add_test_case print_struct
}
