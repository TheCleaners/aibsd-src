#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#

#
# A utility whose output is lost, for example because the disk is full,
# fails and says so.  Each line below is a command that writes something.
#
check()
{
	local bad=0 cmd rc

	[ -c /dev/full ] || atf_skip "no /dev/full"

	printf 'b\na\nb\n' >f
	printf 'a 1\nb 2\n' >g
	printf 'a b\n' >t
	while read -r cmd; do
		# It works, and does write, when there is room ...
		if ! (eval "$cmd") >out 2>err </dev/null || ! [ -s out ]; then
			echo "does not work here: $cmd"
			cat err
			bad=1
			continue
		fi
		# ... so without room it has to complain.
		rc=0
		(eval "$cmd") >/dev/full 2>err </dev/null || rc=$?
		if [ $rc -eq 0 ]; then
			echo "status 0: $cmd"
			bad=1
		elif [ $rc -gt 128 ]; then
			echo "status $rc: $cmd"
			bad=1
		elif ! [ -s err ]; then
			echo "no message: $cmd"
			bad=1
		fi
	done
	[ $bad -eq 0 ] || atf_fail "see the output"
}

atf_test_case text
text_head()
{
	atf_set "descr" "Utilities that filter text notice a full disk"
}
text_body()
{
	check <<'EOF'
asa f
awk '{ print }' f
cat f
column f
comm t t
cut -c1 f
expand f
fmt f
fold f
grep b f
head f
head -c 1 f
hexdump f
iconv -f UTF-8 -t UTF-8 f
join g g
lam f
m4 f
nl f
od f
paste f f
pr f
rev f
rs <f
sed p f
sort f
tail f
tail -n +1 f
tr a b <f
tsort t
unexpand -a f
uniq f
unvis f
uuencode f f
vis f
EOF
}

atf_test_case files
files_head()
{
	atf_set "descr" "Utilities that tell about files notice a full disk"
}
files_body()
{
	check <<'EOF'
basename /a/b
cksum f
csplit f 2
df
dirname /a/b
du f
find f
ls f
ls -l f
md5 f
sha256 f
stat f
sum f
wc f
which ls
EOF
}

atf_test_case system
system_head()
{
	atf_set "descr" "Utilities that tell about the system notice a full disk"
}
system_body()
{
	check <<'EOF'
date
getent passwd root
hostname
id
locale
printenv PATH
ps -p 1
uname
uptime
vmstat
EOF
}

atf_test_case misc
misc_head()
{
	atf_set "descr" "Other utilities notice a full disk"
}
misc_body()
{
	check <<'EOF'
banner hi
cal
echo '1+1' | bc
echo '1 1+p' | dc
echo hi
expr 1 + 1
jot 5
printf hi
seq 5
EOF
}

atf_test_case closed
closed_head()
{
	atf_set "descr" "Without output, a closed stdout is no error"
}
closed_body()
{
	: >empty
	atf_check -s exit:0 -o empty -e empty -x 'sort empty >&-'
	atf_check -s exit:0 -o empty -e empty -x 'find empty -name x >&-'
	echo x >f
	atf_check -s exit:2 -o empty -e match:'stdout' -x 'sort f >&-'
}

atf_init_test_cases()
{
	atf_add_test_case text
	atf_add_test_case files
	atf_add_test_case system
	atf_add_test_case misc
	atf_add_test_case closed
}
