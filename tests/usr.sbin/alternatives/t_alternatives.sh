#
#	$NetBSD$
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

# The tests work on a root of their own (-r), with two providers of a
# group "cc": base's "old" (priority 10) and a registered "new" (20).

ALT=${ALTERNATIVES:-alternatives}

# provider <file> <group> <provider> <priority> <name>...
#
#	Write a provider file linking /usr/bin/<name> to
#	/opt/<provider>/bin/<name>, and make those files under root.
#
provider()
{
	local f g p pri n

	f=$1 g=$2 p=$3 pri=$4
	shift 4
	{
		echo "group $g"
		echo "provider $p"
		echo "priority $pri"
		for n; do
			echo "link /usr/bin/$n /opt/$p/bin/$n"
		done
	} >"$f"
	mkdir -p "root/opt/$p/bin"
	for n; do
		echo "$p $n" >"root/opt/$p/bin/$n"
	done
}

setup()
{
	mkdir -p root/usr/bin root/usr/share/alternatives/cc
	provider root/usr/share/alternatives/cc/old cc old 10 cc c++ cpp
	provider new cc new 20 cc c++ ld
}

# follows <name> <provider>
#
#	/usr/bin/<name> links to <provider>'s file, through
#	/etc/alternatives.
#
follows()
{
	atf_check -o inline:"/etc/alternatives/$1\n" readlink "root/usr/bin/$1"
	atf_check -o inline:"/opt/$2/bin/$1\n" \
	    readlink "root/etc/alternatives/$1"
	# The links are absolute: read the file under root.
	atf_check -o inline:"$2 $1\n" cat "root/opt/$2/bin/$1"
}

atf_test_case auto
auto_head()
{
	atf_set "descr" "auto follows the highest priority"
}
auto_body()
{
	setup
	atf_check $ALT -r root update
	follows cc old
	follows cpp old
	atf_check $ALT -r root register new
	follows cc new
	follows c++ new
	follows ld new
	# new has no cpp: its links go.
	atf_check -s not-exit:0 test -h root/usr/bin/cpp
	atf_check -s not-exit:0 test -h root/etc/alternatives/cpp
	atf_check -o inline:"  cc old 10\n* cc new 20\n" $ALT -r root list cc
}

atf_test_case set
set_head()
{
	atf_set "descr" "set holds a provider until auto"
}
set_body()
{
	setup
	atf_check $ALT -r root register new
	atf_check $ALT -r root set cc old
	follows cc old
	follows cpp old
	atf_check -s not-exit:0 test -h root/usr/bin/ld
	atf_check -o inline:"old\n" cat root/var/db/alternatives/state/cc
	atf_check -o match:"^group cc: old, following old" $ALT -r root show cc
	atf_check $ALT -r root auto cc
	follows cc new
	atf_check -s not-exit:0 -e match:"no provider" \
	    $ALT -r root set cc bogus
}

atf_test_case unregister
unregister_head()
{
	atf_set "descr" "unregister falls back, and takes the links only it had"
}
unregister_body()
{
	setup
	atf_check $ALT -r root register new
	atf_check $ALT -r root set cc new
	atf_check $ALT -r root unregister cc new
	follows cc old
	follows cpp old
	atf_check -s not-exit:0 test -h root/usr/bin/ld
	atf_check -s not-exit:0 test -h root/etc/alternatives/ld
	atf_check -s not-exit:0 -e match:"not registered" \
	    $ALT -r root unregister cc old
}

atf_test_case leave_files
leave_files_head()
{
	atf_set "descr" "files that are not its links are left alone"
}
leave_files_body()
{
	setup
	echo mine >root/usr/bin/cc
	atf_check -e match:"/usr/bin/cc: not a link" $ALT -r root update
	atf_check -o inline:"mine\n" cat root/usr/bin/cc
	follows cpp old
}

atf_test_case missing_target
missing_target_head()
{
	atf_set "descr" "a link to a missing file is not made"
}
missing_target_body()
{
	setup
	rm root/opt/old/bin/cpp
	atf_check $ALT -r root update
	follows cc old
	atf_check -s not-exit:0 test -h root/usr/bin/cpp
}

atf_test_case base_protected
base_protected_head()
{
	atf_set "descr" "base's providers cannot be registered over"
}
base_protected_body()
{
	setup
	provider old cc old 99 cc
	atf_check -s not-exit:0 -e match:"base's" $ALT -r root register old
}

atf_test_case bad_files
bad_files_head()
{
	atf_set "descr" "malformed provider files are refused"
}
bad_files_body()
{
	setup
	printf 'group cc\nprovider x\npriority high\n' >bad
	atf_check -s not-exit:0 -e match:"priority" $ALT -r root register bad
	printf 'group cc\nprovider x\npriority 1\nlink bin/x /x\n' >bad
	atf_check -s not-exit:0 -e match:"bad link" $ALT -r root register bad
	printf 'group cc\nprovider x\npriority 1\nlink /a/x /x\nlink /b/x /y\n' \
	    >bad
	atf_check -s not-exit:0 -e match:"two links" $ALT -r root register bad
	printf 'group ../cc\nprovider x\npriority 1\n' >bad
	atf_check -s not-exit:0 -e match:"invalid group" \
	    $ALT -r root register bad
}

atf_test_case dry_run
dry_run_head()
{
	atf_set "descr" "-n changes nothing"
}
dry_run_body()
{
	setup
	atf_check -o match:"ln -s" $ALT -n -r root update
	atf_check -s not-exit:0 test -e root/usr/bin/cc
	atf_check -s not-exit:0 test -e root/etc/alternatives
}

atf_test_case clash
clash_head()
{
	atf_set "descr" "providers may not link one name at two paths"
}
clash_body()
{
	setup
	atf_check $ALT -r root update
	printf 'group cc\nprovider odd\npriority 5\nlink /usr/sbin/cc /x\n' \
	    >odd
	atf_check -s not-exit:0 -e match:"cc at different paths" \
	    $ALT -r root register odd
	atf_check -s not-exit:0 test -e root/var/db/alternatives/registry/cc/odd
	follows cc old
}

atf_test_case dry_run_changes
dry_run_changes_head()
{
	atf_set "descr" "-n shows the changes set, register and unregister make"
}
dry_run_changes_body()
{
	setup
	atf_check $ALT -r root update
	atf_check -o match:"ln -sfn /opt/new/bin/cc " \
	    -o match:"ln -s /etc/alternatives/ld " \
	    $ALT -n -r root register new
	follows cc old
	atf_check $ALT -r root register new
	atf_check -o match:"ln -sfn /opt/old/bin/cc " \
	    $ALT -n -r root set cc old
	follows cc new
	atf_check -o match:"rm -f root/etc/alternatives/ld" \
	    -o match:"ln -sfn /opt/old/bin/cc " \
	    $ALT -n -r root unregister cc new
	follows cc new
	follows ld new
}

atf_init_test_cases()
{
	atf_add_test_case auto
	atf_add_test_case set
	atf_add_test_case unregister
	atf_add_test_case leave_files
	atf_add_test_case missing_target
	atf_add_test_case base_protected
	atf_add_test_case bad_files
	atf_add_test_case dry_run
	atf_add_test_case clash
	atf_add_test_case dry_run_changes
}
