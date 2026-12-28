#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#
# Make assembly from same.list: for each function a jump, for each variable
# a function that ld.elf_so asks for its address.

BEGIN {
	print "\t.text"
	n = split("environ __environ:environ _environ:environ " \
	    "optarg optind opterr optopt " \
	    "in6addr_any in6addr_loopback", vars, " ")
	for (i = 1; i <= n; i++) {
		if (split(vars[i], v, ":") == 1)
			v[2] = v[1]
		begin(v[1], "gnu_indirect_function")
		printf "\tmovq\t%s@GOTPCREL(%%rip), %%rax\n\tret\n", v[2]
		end(v[1])
	}
}

/^#/ || NF == 0 { next }

{
	begin($1, "function")
	printf "\tjmp\t*%s@GOTPCREL(%%rip)\n", $NF
	end($1)
}

END { print "\t.section .note.GNU-stack,\"\",@progbits" }

function begin(name, type) {
	printf "\t.p2align 4\n\t.globl\tgl_%s\n", name
	printf "\t.type\tgl_%s, @%s\ngl_%s:\n", name, type, name
}

function end(name) {
	printf "\t.size\tgl_%s, .-gl_%s\n", name, name
	printf "\t.symver\tgl_%s, %s@GLIBC_2.2.5\n", name, name
}
