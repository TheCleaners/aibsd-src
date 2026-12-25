# $NetBSD: t_grep.sh,v 1.11 2026/08/08 00:16:54 riastradh Exp $
#
# Copyright (c) 2008, 2009, 2021, 2024 The NetBSD Foundation, Inc.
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
# THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
# ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
# TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
# PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
# BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
# CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
# SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
# INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
# CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
# ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
# POSSIBILITY OF SUCH DAMAGE.
#

atf_test_case basic
basic_head()
{
	atf_set "descr" "Checks basic functionality"
}
basic_body()
{
	atf_check -o file:"$(atf_get_srcdir)/d_basic.out" -x \
	    'jot 10000 | grep 123'
}

atf_test_case binary
binary_head()
{
	atf_set "descr" "Checks handling of binary files"
}
binary_body()
{
	dd if=/dev/zero count=1 of=test.file
	echo -n "foobar" >> test.file
	atf_check -o file:"$(atf_get_srcdir)/d_binary.out" grep foobar test.file
}

atf_test_case recurse
recurse_head()
{
	atf_set "descr" "Checks recursive searching"
}
recurse_body()
{
	mkdir -p recurse/a/f recurse/d
	echo -e "cod\ndover sole\nhaddock\nhalibut\npilchard" > recurse/d/fish
	echo -e "cod\nhaddock\nplaice" > recurse/a/f/favourite-fish

	atf_check -o file:"$(atf_get_srcdir)/d_recurse.out" -x "grep -r haddock recurse | sort"
}

atf_test_case recurse_noarg
recurse_noarg_head()
{
	atf_set "descr" "Checks recursive searching without file argument"
}
recurse_noarg_body()
{
	mkdir -p recurse/a/f recurse/d
	echo -e "cod\ndover sole\nhaddock\nhalibut\npilchard" > recurse/d/fish
	echo -e "cod\nhaddock\nplaice" > recurse/a/f/favourite-fish

	atf_check -o file:"$(atf_get_srcdir)/d_recurse_noarg.out" -x "cd recurse && grep -r haddock | sort"
}

atf_test_case recurse_symlink
recurse_symlink_head()
{
	atf_set "descr" "Checks symbolic link recursion"
}
recurse_symlink_body()
{
	mkdir -p test/c/d
	(cd test/c/d && ln -s ../d .)
	echo "Test string" > test/c/match

	atf_check -o file:"$(atf_get_srcdir)/d_recurse_symlink.out" \
	    -e file:"$(atf_get_srcdir)/d_recurse_symlink.err" \
	    grep -R string test
	atf_check -o file:"$(atf_get_srcdir)/d_recurse_symlink.out" \
	    grep -r string test
}

atf_test_case word_regexps
word_regexps_head()
{
	atf_set "descr" "Checks word-regexps"
}
word_regexps_body()
{
	atf_check -o file:"$(atf_get_srcdir)/d_word_regexps.out" \
	    grep -w separated $(atf_get_srcdir)/d_input
}

atf_test_case word_locale
word_locale_head()
{
	atf_set "descr" "Checks word search with locale"
}
word_locale_body()
{
	echo "array[]" > "input"

	# In the default locale, word search works.
	atf_check -o file:"input" \
	    env LC_ALL=C grep "array" "input"
	atf_check -o file:"input" \
	    env LC_ALL=C grep -w "array" "input"

	atf_check -o file:"input" \
	    env LC_ALL="C.UTF-8" grep -w "array" "input"
}

atf_test_case word_in_line
word_in_line_head()
{
	atf_set "descr" "Checks word search in different locations of a line"
}
word_in_line_body()
{
	# See usr.bin/grep/util.c, "Check for whole word match", which
	# looks suspiciously wrong.  And indeed, NetBSD grep does not
	# survive this test.  GNU Grep does.

	echo "begin middle end" > "input"

	# A word at the beginning of a line is found.
	atf_check -o file:"input" \
	    env LC_ALL=C grep -w "begin" "input"

	# A word in the middle of a line is found.
	atf_check -o file:"input" \
	    env LC_ALL=C grep -w "middle" "input"

	# A word at the end of a line is found.
	atf_check -o file:"input" \
	    env LC_ALL=C grep -w "end" "input"

	# A subword at the beginning of a line is not found.
	atf_check -s exit:1 -o empty \
	    env LC_ALL=C grep -w "be" "input"

	# A subword in the middle of a line is not found.
	atf_check -s exit:1 -o empty \
	    env LC_ALL=C grep -w "mid" "input"
	atf_check -s exit:1 -o empty \
	    env LC_ALL=C grep -w "dle" "input"

	# A subword at the end of a line is not found.
	atf_check -s exit:1 -o empty \
	    env LC_ALL=C grep -w "nd" "input"
}

atf_test_case word_in_line_utf8
word_in_line_utf8_head()
{
	atf_set "descr" "Checks word search at the beginning of a line"
}
word_in_line_utf8_body()
{
	# See usr.bin/grep/util.c, "Check for whole word match", which
	# looks suspiciously wrong.  And indeed, NetBSD grep does not
	# survive this test.  GNU Grep does.

	echo "begin middle end" > "input"

	# A word at the beginning of a line is found.
	atf_check -o file:"input" \
	    env LC_ALL="C.UTF-8" grep -w "begin" "input"

	# A word in the middle of a line is found.
	atf_check -o file:"input" \
	    env LC_ALL="C.UTF-8" grep -w "middle" "input"

	# A word at the end of a line is found.
	atf_check -o file:"input" \
	    env LC_ALL="C.UTF-8" grep -w "end" "input"

	# A subword at the beginning of a line is not found.
	atf_check -s exit:1 -o empty \
	    env LC_ALL="C.UTF-8" grep -w "be" "input"

	# A subword in the middle of a line is not found.
	atf_check -s exit:1 -o empty \
	    env LC_ALL="C.UTF-8" grep -w "mid" "input"
	atf_check -s exit:1 -o empty \
	    env LC_ALL="C.UTF-8" grep -w "dle" "input"

	# A subword at the end of a line is not found.
	atf_check -s exit:1 -o empty \
	    env LC_ALL="C.UTF-8" grep -w "nd" "input"
}

atf_test_case begin_end
begin_end_head()
{
	atf_set "descr" "Checks handling of line beginnings and ends"
}
begin_end_body()
{
	atf_check -o file:"$(atf_get_srcdir)/d_begin_end_a.out" \
	    grep ^Front "$(atf_get_srcdir)/d_input"

	atf_check -o file:"$(atf_get_srcdir)/d_begin_end_b.out" \
	    grep ending$ "$(atf_get_srcdir)/d_input"
}

atf_test_case ignore_case
ignore_case_head()
{
	atf_set "descr" "Checks ignore-case option"
}
ignore_case_body()
{
	atf_check -o file:"$(atf_get_srcdir)/d_ignore_case.out" \
	    grep -i Upper "$(atf_get_srcdir)/d_input"
}

atf_test_case invert
invert_head()
{
	atf_set "descr" "Checks selecting non-matching lines with -v option"
}
invert_body()
{
	atf_check -o file:"$(atf_get_srcdir)/d_invert.out" \
	    grep -v fish "$(atf_get_srcdir)/d_invert.in"
}

atf_test_case whole_line
whole_line_head()
{
	atf_set "descr" "Checks whole-line matching with -x flag"
}
whole_line_body()
{
	atf_check -o file:"$(atf_get_srcdir)/d_whole_line.out" \
	    grep -x matchme "$(atf_get_srcdir)/d_input"
}

atf_test_case negative
negative_head()
{
	atf_set "descr" "Checks handling of files with no matches"
}
negative_body()
{
	atf_check -s ne:0 grep "not a hope in hell" "$(atf_get_srcdir)/d_input"
}

atf_test_case context
context_head()
{
	atf_set "descr" "Checks displaying context with -A, -B and -C flags"
}
context_body()
{
	cp $(atf_get_srcdir)/d_context_*.* .

	atf_check -o file:d_context_a.out grep -C2 bamboo d_context_a.in
	atf_check -o file:d_context_b.out grep -A3 tilt d_context_a.in
	atf_check -o file:d_context_c.out grep -B4 Whig d_context_a.in
	atf_check -o file:d_context_d.out grep -C1 pig d_context_a.in d_context_b.in
}

atf_test_case file_exp
file_exp_head()
{
	atf_set "descr" "Checks reading expressions from file"
}
file_exp_body()
{
	atf_check -o file:"$(atf_get_srcdir)/d_file_exp.out" -x \
	    'jot 21 -1 1.00 | grep -f '"$(atf_get_srcdir)"'/d_file_exp.in'
}

atf_test_case egrep
egrep_head()
{
	atf_set "descr" "Checks matching special characters with egrep"
}
egrep_body()
{
	atf_check -o file:"$(atf_get_srcdir)/d_egrep.out" \
		egrep '\?|\*$$' "$(atf_get_srcdir)/d_input"
}

atf_test_case zgrep
zgrep_head()
{
	atf_set "descr" "Checks handling of gzipped files with zgrep"
}
zgrep_body()
{
	cp "$(atf_get_srcdir)/d_input" .
	gzip d_input || atf_fail "gzip failed"

	atf_check -o file:"$(atf_get_srcdir)/d_zgrep.out" zgrep -h line d_input.gz
}

atf_test_case nonexistent
nonexistent_head()
{
	atf_set "descr" "Checks that -s flag suppresses error" \
	                "messages about nonexistent files"
}
nonexistent_body()
{
	atf_check -s ne:0 grep -s foobar nonexistent
}

atf_test_case context2
context2_head()
{
	atf_set "descr" "Checks displaying context with -z flag"
}
context2_body()
{
	printf "haddock\000cod\000plaice\000" > test1
	printf "mackeral\000cod\000crab\000" > test2

	atf_check -o file:"$(atf_get_srcdir)/d_context2_a.out" \
	    grep -z -A1 cod test1 test2

	atf_check -o file:"$(atf_get_srcdir)/d_context2_b.out" \
	    grep -z -B1 cod test1 test2

	atf_check -o file:"$(atf_get_srcdir)/d_context2_c.out" \
	    grep -z -C1 cod test1 test2
}

atf_test_case pr_58849
pr_58849_head()
{
	atf_set "descr" "Checks overlapping patterns in whole-line search"
}
pr_58849_body()
{
	printf '%s\n' __bss_start__ __bss_end__ hello > input

	# The line '__bss_end__' must not occur in the output.
	atf_check -o inline:'__bss_start__\nhello\n' \
	    grep -Fvx -e _end -e __bss_end__ input

	# Listing the most specific pattern first works around PR bin/58849.
	atf_check -o inline:'__bss_start__\nhello\n' \
	    grep -Fvx -e __bss_end__ -e _end input
}

atf_test_case pr_60552 cleanup
pr_60552_head()
{
	atf_set "descr" "Checks case-insensitive UTF-16 matches with color"
}
pr_60552_body()
{
	local d

	d=$(atf_get_srcdir)
	atf_check -o ignore grep -i est --color=always "$d/d_pr60552"
}
pr_60552_cleanup()
{

	test -f grep.core || return 0
	gdb -batch -ex bt grep grep.core
}

atf_test_case oflag_zerolen
oflag_zerolen_head()
{
	atf_set "descr" "Check behavior of zero-length matches with -o flag"
}
oflag_zerolen_body()
{
	echo 01:1:01 > in
	atf_check -o inline:'0\n:\n:0\n' grep -Eo '(^|:)0*' in
	echo 1:1:01 > in
	atf_check -o inline:':\n:0\n' grep -Eo '(^|:)0*' in
	echo 'bla bla' > in
	atf_check -o inline:'bla\nbla\n' grep -Eo '[[:alnum:]]*' in
	printf 'bla\nbla\n\n' > in
	atf_check -o empty grep -Eo '' in
	echo abcdef > in
	atf_check -o inline:'ab\n' grep -o -e ab -e bc in
	atf_check -o inline:'ab\n' grep -o -e bc -e ab in
}

atf_test_case xflag
xflag_head()
{
	atf_set "descr" "Check that we actually get a match with -x flag (FreeBSD PR 180990)"
}
xflag_body()
{
	echo 128 > match_file
	jot 128 > pattern_file
	atf_check -o file:match_file grep -xf pattern_file match_file
}

atf_test_case color
color_head()
{
	atf_set "descr" "Check --color support"
}
color_body()
{
	b="\\033[01;31m\\033[K"
	e="\\033[m\\033[K"

	printf '%s\n' 'abcd*' 'abc$' '^abc' > pat
	echo 'abcd*' > in
	atf_check -o file:in grep --color=auto -e '.*' -e 'a' in

	printf '%s\n' foiwuet ljfabcdddjl abcaaa zzzabc > in
	atf_check -o inline:"ljf${b}abcddd${e}jl\n${b}abc${e}aaa\nzzz${b}abc${e}\n" \
	    grep --color=always -f pat in

	# Any number of matches in a line.
	line= colored=
	for i in $(jot 70); do
		line=${line}foobar
		colored="${colored}${b}foo${e}bar"
	done
	echo $line > in
	atf_check -o inline:"$colored\n" grep --color=always foo in

	# The context is not marked, nor what -v selects.
	printf 'a\nb\na\n' > in
	atf_check -o inline:"1:${b}a${e}\n2-b\n" \
	    grep --color=always -n -m1 -A1 a in
	atf_check -o inline:"b\n" grep --color=always -v a in

	# Other colours.
	echo a > in
	atf_check -o inline:'\033[7m\033[Ka\033[m\033[K\n' \
	    env GREP_COLOR=7 grep --color=always a in
	atf_check -o inline:'\033[1;4m\033[Ka\033[m\033[K\n' \
	    env GREP_COLOR=7 GREP_COLORS='fn=35:mt=1;4:ne' \
	    grep --color=always a in
	atf_check -o inline:"${b}a${e}\n" \
	    env GREP_COLOR='7m evil' grep --color=always a in
}

atf_test_case f_file_empty
f_file_empty_head()
{
	atf_set "descr" "Check for handling of a null byte in empty file, specified by -f (FreeBSD PR 202022)"
}
f_file_empty_body()
{
	printf "\0\n" > nulpat

	echo "Fish zebra monkey suits" > in
	atf_check -s exit:1 grep -f nulpat in
}

atf_test_case escmap
escmap_head()
{
	atf_set "descr" "Check proper handling of escaped vs. unescaped dot expressions (FreeBSD PR 175314)"
}
escmap_body()
{
	echo f.oo > in
	atf_check -s exit:1 grep -o 'f.o\.' in
	atf_check -o file:in grep -o 'f.o.' in
}

atf_test_case egrep_empty_invalid
egrep_empty_invalid_head()
{
	atf_set "descr" "Check for handling of an invalid empty pattern (FreeBSD PR 194823)"
}
egrep_empty_invalid_body()
{
	atf_check -e ignore -s not-exit:0 egrep '{' /dev/null
}

atf_test_case zerolen
zerolen_head()
{
	atf_set "descr" "Check for successful zero-length matches with ^$"
}
zerolen_body()
{
	printf "Eggs\n\nCheese" > test1

	atf_check -o inline:"\n" grep -e "^$" test1

	atf_check -o inline:"Eggs\nCheese\n" grep -v -e "^$" test1
}

atf_test_case wflag_emptypat
wflag_emptypat_head()
{
	atf_set "descr" "Check for proper handling of -w with an empty pattern (FreeBSD PR 105221)"
}
wflag_emptypat_body()
{
	printf "" > test1
	printf "\n" > test2
	printf "qaz" > test3
	printf " qaz\n" > test4

	# It matches where no word character is on either side.
	atf_check -s exit:1 -o empty grep -w -e "" test1
	atf_check -o file:test2 grep -w -e "" test2
	atf_check -s exit:1 -o empty grep -w -e "" test3
	atf_check -o file:test4 grep -w -e "" test4
}

atf_test_case xflag_emptypat
xflag_emptypat_body()
{
	printf "" > test1
	printf "\n" > test2
	printf "qaz" > test3
	printf " qaz\n" > test4

	atf_check -s exit:1 -o empty grep -x -e "" test1

	atf_check -o file:test2 grep -x -e "" test2

	atf_check -s exit:1 -o empty grep -x -e "" test3

	atf_check -s exit:1 -o empty grep -x -e "" test4

	printf 'a\n\n\nb\n' > test5
	atf_check -o inline:"2\n" grep -Fxc '' test5
	atf_check -o inline:"2\n" grep -Fvxc '' test5
}

atf_test_case xflag_emptypat_plus
xflag_emptypat_plus_body()
{
	printf "foo\n\nbar\n\nbaz\n" > target
	printf "foo\n \nbar\n \nbaz\n" > target_spacelines
	printf "foo\nbar\nbaz\n" > matches
	printf " \n \n" > spacelines

	printf "foo\n\nbar\n\nbaz\n" > patlist1
	printf "foo\n\nba\n\nbaz\n" > patlist2

	sed -e '/bar/d' target > matches_not2

	# Normal handling first
	atf_check -o file:target grep -Fxf patlist1 target
	atf_check -o file:matches grep -Fxf patlist1 target_spacelines
	atf_check -o file:matches_not2 grep -Fxf patlist2 target

	# -v handling
	atf_check -s exit:1 -o empty grep -Fvxf patlist1 target
	atf_check -o file:spacelines grep -Fxvf patlist1 target_spacelines
}

atf_test_case emptyfile
emptyfile_descr()
{
	atf_set "descr" "Check for proper handling of empty pattern files (FreeBSD PR 253209)"
}
emptyfile_body()
{
	:> epatfile
	echo "blubb" > subj

	# Without any pattern, no line matches, but -v selects them all.
	atf_check -s exit:1 -o empty fgrep -f epatfile subj
	atf_check -o file:subj fgrep -vf epatfile subj
}

atf_test_case excessive_matches
excessive_matches_head()
{
	atf_set "descr" "Check for proper handling of lines with excessive matches (FreeBSD PR 218811)"
}
excessive_matches_body()
{
	for i in $(jot 4096); do
		printf "x" >> test.in
	done

	atf_check -s exit:0 -x '[ $(grep -o x test.in | wc -l) -eq 4096 ]'
	atf_check -s exit:1 -x 'grep -on x test.in | grep -v "1:x"'
}

atf_test_case fgrep_sanity
fgrep_sanity_head()
{
	atf_set "descr" "Check for fgrep sanity, literal expressions only"
}
fgrep_sanity_body()
{
	printf "Foo" > test1

	atf_check -o inline:"Foo\n" fgrep -e "Foo" test1

	atf_check -s exit:1 -o empty fgrep -e "Fo." test1
}

atf_test_case egrep_sanity
egrep_sanity_head()
{
	atf_set "descr" "Check for egrep sanity, EREs only"
}
egrep_sanity_body()
{
	printf "Foobar(ed)" > test1
	printf "M{1}" > test2

	atf_check -o inline:"Foo\n" egrep -o -e "F.." test1

	atf_check -o inline:"Foobar\n" egrep -o -e "F[a-z]*" test1

	atf_check -o inline:"Fo\n" egrep -o -e "F(o|p)" test1

	atf_check -o inline:"(ed)\n" egrep -o -e "\(ed\)" test1

	atf_check -o inline:"M\n" egrep -o -e "M{1}" test2

	atf_check -o inline:"M{1}\n" egrep -o -e "M\{1\}" test2
}

atf_test_case grep_sanity
grep_sanity_head()
{
	atf_set "descr" "Check for basic grep sanity, BREs only"
}
grep_sanity_body()
{
	printf "Foobar(ed)" > test1
	printf "M{1}" > test2

	atf_check -o inline:"Foo\n" grep -o -e "F.." test1

	atf_check -o inline:"Foobar\n" grep -o -e "F[a-z]*" test1

	atf_check -o inline:"Fo\n" grep -o -e "F\(o\)" test1

	atf_check -o inline:"(ed)\n" grep -o -e "(ed)" test1

	atf_check -o inline:"M{1}\n" grep -o -e "M{1}" test2

	atf_check -o inline:"M\n" grep -o -e "M\{1\}" test2
}

atf_test_case wv_combo_break
wv_combo_break_head()
{
	atf_set "descr" "Check for incorrectly matching lines with both -w and -v flags (FreeBSD PR 218467)"
}
wv_combo_break_body()
{
	printf "x xx\n" > test1
	printf "xx x\n" > test2

	atf_check -o file:test1 grep -w "x" test1
	atf_check -o file:test2 grep -w "x" test2

	atf_check -s exit:1 grep -v -w "x" test1
	atf_check -s exit:1 grep -v -w "x" test2
}

atf_test_case ocolor_metadata
ocolor_metadata_head()
{
	atf_set "descr" "Check for -n/-b producing per-line metadata output"
}
ocolor_metadata_body()
{
	printf "xxx\nyyyy\nzzz\nfoobarbaz\n" > test1
	check_expr="^[^:]*[0-9][^:]*:[^:]+$"

	atf_check -o inline:"1:1:xx\n" grep -bon "xx$" test1

	atf_check -o inline:"2:4:yyyy\n" grep -bn "yy" test1

	atf_check -o inline:"2:6:yy\n" grep -bon "yy$" test1

	# These checks ensure that grep isn't producing bogus line numbering
	# in the middle of a line.
	atf_check -s exit:1 -x \
	    "grep -Eon 'x|y|z|f' test1 | grep -Ev '${check_expr}'"

	atf_check -s exit:1 -x \
	    "grep -En 'x|y|z|f' --color=always test1 | grep -Ev '${check_expr}'"

	atf_check -s exit:1 -x \
	    "grep -Eon 'x|y|z|f' --color=always test1 | grep -Ev '${check_expr}'"
}

atf_test_case grep_nomatch_flags
grep_nomatch_flags_head()
{
	atf_set "descr" "Check for no match (-c, -l, -L, -q) flags not producing line matches or context (FreeBSD PR 219077)"
}

grep_nomatch_flags_body()
{
	printf "A\nB\nC\n" > test1

	atf_check -o inline:"1\n" grep -c -C 1 -e "B" test1
	atf_check -o inline:"1\n" grep -c -B 1 -e "B" test1
	atf_check -o inline:"1\n" grep -c -A 1 -e "B" test1
	atf_check -o inline:"1\n" grep -c -C 1 -e "B" test1

	atf_check -o inline:"test1\n" grep -l -e "B" test1
	atf_check -o inline:"test1\n" grep -l -B 1 -e "B" test1
	atf_check -o inline:"test1\n" grep -l -A 1 -e "B" test1
	atf_check -o inline:"test1\n" grep -l -C 1 -e "B" test1

	# The status says whether there are such lines, not files.
	atf_check -s exit:1 -o inline:"test1\n" grep -L -e "D" test1
	atf_check -o empty grep -L -e "B" test1

	atf_check -o empty grep -q -e "B" test1
	atf_check -o empty grep -q -B 1 -e "B" test1
	atf_check -o empty grep -q -A 1 -e "B" test1
	atf_check -o empty grep -q -C 1 -e "B" test1
}

atf_test_case badcontext
badcontext_head()
{
	atf_set "descr" "Check for handling of invalid context arguments"
}
badcontext_body()
{
	printf "A\nB\nC\n" > test1

	atf_check -s not-exit:0 -e ignore grep -A "-1" "B" test1

	atf_check -s not-exit:0 -e ignore grep -B "-1" "B" test1

	atf_check -s not-exit:0 -e ignore grep -C "-1" "B" test1

	atf_check -s not-exit:0 -e ignore grep -A "B" "B" test1

	atf_check -s not-exit:0 -e ignore grep -B "B" "B" test1

	atf_check -s not-exit:0 -e ignore grep -C "B" "B" test1
}

atf_test_case binary_flags
binary_flags_head()
{
	atf_set "descr" "Check output for binary flags (-a, -I, -U, --binary-files)"
}
binary_flags_body()
{
	printf "A\000B\000C" > test1
	printf "A\n\000B\n\000C" > test2
	binmatchtext="Binary file test1 matches\n"

	# Binaries not treated as text (default, -U)
	atf_check -o inline:"${binmatchtext}" grep 'B' test1
	atf_check -o inline:"${binmatchtext}" grep 'B' -C 1 test1

	atf_check -o inline:"${binmatchtext}" grep -U 'B' test1
	atf_check -o inline:"${binmatchtext}" grep -U 'B' -C 1 test1

	# Binary, -a, no newlines
	atf_check -o inline:"A\000B\000C\n" grep -a 'B' test1
	atf_check -o inline:"A\000B\000C\n" grep -a 'B' -C 1 test1

	# Binary, -a, newlines
	atf_check -o inline:"\000B\n" grep -a 'B' test2
	atf_check -o inline:"A\n\000B\n\000C\n" grep -a 'B' -C 1 test2

	# Binary files ignored
	atf_check -s exit:1 grep -I 'B' test2

	# --binary-files equivalence
	atf_check -o inline:"${binmatchtext}" grep --binary-files=binary 'B' test1
	atf_check -o inline:"A\000B\000C\n" grep --binary-files=text 'B' test1
	atf_check -s exit:1 grep --binary-files=without-match 'B' test2
}

atf_test_case mmap
mmap_head()
{
	atf_set "descr" "Check basic matching with --mmap flag"
}
mmap_body()
{
	printf "A\nB\nC\n" > test1

	atf_check -s exit:0 -o inline:"B\n" grep --mmap -oe "B" test1
	atf_check -s exit:1 grep --mmap -e "Z" test1
}

atf_test_case matchall
matchall_head()
{
	atf_set "descr" "Check proper behavior of matching all with an empty string"
}
matchall_body()
{
	printf "" > test1
	printf "A" > test2
	printf "A\nB" > test3

	atf_check -o inline:"test2:A\ntest3:A\ntest3:B\n" grep "" test1 test2 test3
	atf_check -o inline:"test3:A\ntest3:B\ntest2:A\n" grep "" test3 test1 test2
	atf_check -o inline:"test2:A\ntest3:A\ntest3:B\n" grep "" test2 test3 test1

	atf_check -s exit:1 grep "" test1
}

atf_test_case fgrep_multipattern
fgrep_multipattern_head()
{
	atf_set "descr" "Check proper behavior with multiple patterns supplied to fgrep"
}
fgrep_multipattern_body()
{
	printf "Foo\nBar\nBaz" > test1

	atf_check -o inline:"Foo\nBaz\n" grep -F -e "Foo" -e "Baz" test1
	atf_check -o inline:"Foo\nBaz\n" grep -F -e "Baz" -e "Foo" test1
	atf_check -o inline:"Bar\nBaz\n" grep -F -e "Bar" -e "Baz" test1
}

atf_test_case fgrep_icase
fgrep_icase_head()
{
	atf_set "descr" "Check proper handling of -i supplied to fgrep"
}
fgrep_icase_body()
{
	printf "Foo\nBar\nBaz" > test1

	atf_check -o inline:"Foo\nBaz\n" grep -Fi -e "foo" -e "baz" test1
	atf_check -o inline:"Foo\nBaz\n" grep -Fi -e "baz" -e "foo" test1
	atf_check -o inline:"Bar\nBaz\n" grep -Fi -e "bar" -e "baz" test1
	atf_check -o inline:"Bar\nBaz\n" grep -Fi -e "BAR" -e "bAz" test1
}

atf_test_case fgrep_oflag
fgrep_oflag_head()
{
	atf_set "descr" "Check proper handling of -o supplied to fgrep"
}
fgrep_oflag_body()
{
	printf "abcdefghi\n" > test1

	atf_check -o inline:"a\n" grep -Fo "a" test1
	atf_check -o inline:"i\n" grep -Fo "i" test1
	atf_check -o inline:"abc\n" grep -Fo "abc" test1
	atf_check -o inline:"fgh\n" grep -Fo "fgh" test1
	atf_check -o inline:"cde\n" grep -Fo "cde" test1
	atf_check -o inline:"bcd\n" grep -Fo -e "bcd" -e "cde" test1
	atf_check -o inline:"bcd\nefg\n" grep -Fo -e "bcd" -e "efg" test1

	atf_check -s exit:1 grep -Fo "xabc" test1
	atf_check -s exit:1 grep -Fo "abcx" test1
	atf_check -s exit:1 grep -Fo "xghi" test1
	atf_check -s exit:1 grep -Fo "ghix" test1
	atf_check -s exit:1 grep -Fo "abcdefghiklmnopqrstuvwxyz" test1
}

atf_test_case cflag
cflag_head()
{
	atf_set "descr" "Check proper handling of -c"
}
cflag_body()
{
	printf "a\nb\nc\n" > test1

	atf_check -o inline:"1\n" grep -Ec "a" test1
	atf_check -o inline:"2\n" grep -Ec "a|b" test1
	atf_check -o inline:"3\n" grep -Ec "a|b|c" test1

	atf_check -o inline:"test1:2\n" grep -EHc "a|b" test1
}

atf_test_case mflag
mflag_head()
{
	atf_set "descr" "Check proper handling of -m"
}
mflag_body()
{
	printf "a\nb\nc\nd\ne\nf\n" > test1

	atf_check -o inline:"1\n" grep -m 1 -Ec "a" test1
	atf_check -o inline:"2\n" grep -m 2 -Ec "a|b" test1
	atf_check -o inline:"3\n" grep -m 3 -Ec "a|b|c|f" test1

	atf_check -o inline:"test1:2\n" grep -m 2 -EHc "a|b|e|f" test1
}

atf_test_case mflag_trail_ctx
mflag_trail_ctx_head()
{
	atf_set "descr" "Check proper handling of -m with trailing context (FreeBSD PR 253350)"
}
mflag_trail_ctx_body()
{
	printf "foo\nfoo\nbar\nfoo\nbar\nfoo\nbar\n" > test1

	# Should pick up the next line after matching the first.
	atf_check -o inline:"foo\nfoo\n" grep -A1 -m1 foo test1

	# Make sure the trailer is picked up as a non-match!
	atf_check -o inline:"1:foo\n2-foo\n" grep -A1 -nm1 foo test1
}

atf_test_case utf8
utf8_head()
{
	atf_set "descr" "Checks matching of characters in UTF-8"
}
utf8_body()
{
	export LC_ALL=en_US.UTF-8

	printf '%s\n' Straße ÄPFEL Äpfel apfel > in
	atf_check -o inline:'Stra\n' grep -oi stra in
	atf_check -o inline:'ÄPFEL\nÄpfel\n' grep -i äpfel in
	atf_check -o inline:'ÄPFEL\nÄpfel\n' grep -Fi äpfel in
	atf_check -o inline:'ÄPFEL\nÄpfel\n' grep -i -e äpfel -e ö in
	atf_check -o inline:'ÄPFEL\nÄpfel\napfel\n' grep -xi '.pf[e]l' in
	atf_check -o inline:'Straße\n' grep -x 'Stra.e' in
	atf_check -o inline:'ß\n' grep -o '[ß-ü]' in
	atf_check -o inline:'1:4:ß\n' grep -nbo ß in

	# The letters of a word.
	echo 'über öl-é' > in
	atf_check -s exit:1 grep -w ber in
	atf_check -s exit:1 grep -w l in
	atf_check -o inline:'öl\né\n' grep -ow -e 'öl*' -e é in
}

atf_test_case not_utf8
not_utf8_head()
{
	atf_set "descr" "Checks bytes that are no characters"
}
not_utf8_body()
{
	export LC_ALL=en_US.UTF-8

	# They separate, but nothing stands for them.
	printf 'foo\377\nx\303\n' > in
	atf_check -o inline:'foo\0377\n' grep foo in
	atf_check -o inline:'foo\0377\n' grep -w foo in
	atf_check -s exit:1 grep 'foo.' in
	atf_check -o inline:'x\0303\n' grep -i 'X' in

	# As strings, they can be found.
	printf 'O\377\n' > pat
	atf_check -s exit:1 grep -f pat in
	atf_check -o inline:'foo\0377\n' grep -i -f pat in
	printf 'o\377\n' > pat
	atf_check -o inline:'foo\0377\n' grep -f pat in
	atf_check -o inline:'foo\0377\n' grep -F -f pat -e nothing in
	printf 'o\377*\n' > pat
	atf_check -s exit:2 -e not-empty grep -f pat in
}

atf_test_case word_choice
word_choice_head()
{
	atf_set "descr" "Checks -w where not the longest match is a word"
}
word_choice_body()
{
	echo 'ab-c' > in
	atf_check -o inline:'ab\n' grep -ow 'ab-*' in
	echo 'foobar foo' > in
	atf_check -o inline:'foo\n' grep -ow foo in
	atf_check -o inline:'1:7:foo\n' grep -nbow 'fo*' in

	# Only what is next to the match counts.
	echo 'a--b' > in
	atf_check -s exit:1 grep -w -e - in
	atf_check -s exit:1 grep -Ew -e '-+' in
	echo 'a---b' > in
	atf_check -o inline:'1:2:-\n' grep -nbow -e - in
	echo 'x (a)' > in
	atf_check -o file:in grep -w '(a)' in
}

atf_test_case several
several_head()
{
	atf_set "descr" "Checks patterns that have to be kept apart"
}
several_body()
{
	printf '%s\n' 'a)' a b cc cd dd 'x*' xx > in

	# Back-references are to the groups of the same pattern.
	atf_check -o inline:'a)\na\ncc\ndd\nxx\n' \
	    grep -E -e '(a)' -e '(.)\1' in
	atf_check -o inline:'cc\ndd\nxx\n' \
	    grep -e '\(e\)f' -e '\(.\)\1' in
	atf_check -o inline:'cc\ndd\nxx\n' grep -x '\(.\)\1' in
	atf_check -s exit:1 grep -x '\(.\)\1.' in
	atf_check -o inline:'cc\ndd\nxx\n' grep -w '\([a-z]\)\1' in

	# A parenthesis without another one is ordinary in an ERE.
	atf_check -o inline:'a)\nb\n' grep -E -e 'a)' -e b in
	atf_check -o inline:'a)\n' grep -Ex -e 'a)' in
	atf_check -o inline:'a)\n' grep -E -e 'q|a)' -e '[)]' in

	# So is an asterisk at the start of a BRE.
	atf_check -o inline:'b\nx*\n' grep -e '*' -e b in
	atf_check -o inline:'x*\n' grep -x -e 'x\*' -e '*' in

	# An error is in the pattern as it was given.
	atf_check -s exit:2 -e match:'^grep: \(a: ' grep -E -e x -e '(a' in
	atf_check -s exit:2 -e not-empty grep -E -e 'a(' -e ')b' in
	atf_check -s exit:2 -e not-empty grep -E '(?:a)' in
	atf_check -s exit:2 -e match:-E grep -P a in
}

atf_test_case line_ends
line_ends_head()
{
	atf_set "descr" "Checks that no match goes beyond a line"
}
line_ends_body()
{
	printf 'a\nb\na b\nc \n\nd\n' > in
	atf_check -o inline:'a b\n' grep 'a[[:space:]]*b' in
	atf_check -o inline:'a b\n' grep 'a[^x]*b' in
	atf_check -o inline:'c \n' grep '[[:space:]]$' in
	atf_check -o inline:'2:b\n5:\n6:d\n' \
	    grep -En '^(b|[[:space:]]*|d)$' in
	atf_check -o inline:'a\n' grep "a\\'" in
	atf_check -o inline:'d\n' grep '\`d' in

	# Under -z a newline is as good as anything.
	printf 'a\nb\0b c\0' > in
	atf_check -o inline:'a\nb\0' grep -z 'a.b' in
	atf_check -o inline:'b c\0' grep -z '^b' in
	atf_check -o inline:'1\n' grep -zcx 'a[[:space:]]b' in
	atf_check -o inline:'2:4:b\0' grep -znbo '^b' in
}

atf_test_case many_patterns
many_patterns_head()
{
	atf_set "descr" "Checks many patterns with -f"
}
many_patterns_body()
{
	jot 30000 10000 > in
	jot 10000 20000 > pat
	atf_check -o inline:'10000\n' grep -c -f pat in
	atf_check -o inline:'20000\n' grep -vc -f pat in
	atf_check -o inline:'10000\n' grep -Fxc -f pat in
	atf_check -o inline:'10000\n' grep -ixc -f pat in
	atf_check -o inline:'10000\n' grep -wc -f pat in
	jot -w 'x%d$' 300 200 > pat
	jot -w 'x%d' 1000 > in
	atf_check -o inline:'300\n' grep -c -f pat in

	# The longest is what matches, in whatever order they come.
	echo 'xfoobarfoo' > in
	printf '%s\n' foo foobar fo foobaz > pat
	atf_check -o inline:'foobar\nfoo\n' grep -o -f pat in
	atf_check -o inline:'foobar\nfoo\n' grep -oi -f pat in
	atf_check -s exit:1 grep -x -f pat in
}

atf_test_case long
long_head()
{
	atf_set "descr" "Checks long lines and long files"
}
long_body()
{
	jot -b x -s '' 1000000 > line
	{ echo a; cat line; echo b; } > in
	atf_check -o inline:'1:a\n3:b\n' grep -n '[ab]' in
	atf_check -o inline:'3:1000003:b\n' grep -nb b in
	atf_check -o file:line grep xx in
	atf_check -o inline:'1000000\n' -x 'grep -o x in | wc -l | tr -d " "'
	atf_check -o inline:'3:b\n' -x 'cat in | grep -n b'

	jot 200000 > in
	atf_check -o inline:'200000\n' grep -c '' in
	atf_check -o inline:'99999:99999\n199999:199999\n' grep -n 99999 in
	atf_check -o inline:'123456:753080:123456\n' grep -nbx 123456 in
	atf_check -o inline:'777-776\n778:777\n779-778\n' \
	    -x '(echo; cat in) | grep -nx -C1 777'
	jot 200000 | sed -n '1,/^150002$/p' | tail -n 100005 > out
	atf_check -o file:out grep -x -B100002 -A2 150000 in
	atf_check -o file:out -x 'cat in | grep -x -B100002 -A2 150000'
}

atf_test_case nul_bytes
nul_bytes_head()
{
	atf_set "descr" "Checks NUL bytes in files and patterns"
}
nul_bytes_body()
{
	printf 'x\na\0b\nab\n' > in
	atf_check -o inline:'Binary file in matches\n' grep a in
	atf_check -o inline:'2\n' grep -c a in
	atf_check -s exit:1 -o inline:'0\n' grep -Ic a in
	atf_check -s exit:1 -o inline:'in\n' grep -IL a in
	atf_check -o inline:'a\0b\n' grep -a 'a.b' in
	printf 'a\0b\n' > pat
	atf_check -o inline:'a\0b\n' grep -a -f pat in
	atf_check -o inline:'a\0b\n' grep -aF -f pat in
	atf_check -o inline:'a\0b\n' grep -ax -f pat in
	atf_check -s exit:1 grep -z -f pat in

	# What was printed before the first of them was found is text.
	{ jot 100000; printf 'a\0b\n1\n'; } > in
	atf_check -o match:'^10$' -o match:'^Binary file in matches$' \
	    grep 1 in
	atf_check -s exit:1 -o inline:'0\n' grep -c --binary-files=without-match \
	    1 in
}

atf_test_case status
status_head()
{
	atf_set "descr" "Checks the exit status"
}
status_body()
{
	echo foo > in
	atf_check -o ignore grep foo in
	atf_check -s exit:1 grep bar in
	atf_check -s exit:2 -o file:in -e match:nonexistent \
	    grep -h foo nonexistent in
	atf_check -s exit:2 -o file:in grep -hs foo nonexistent in
	atf_check -s exit:0 grep -qs foo nonexistent in
	atf_check -s exit:0 -e ignore grep -q foo nonexistent in
	atf_check -s exit:2 grep -qs bar nonexistent in
	atf_check -s exit:2 -e match:usage grep
	atf_check -s exit:0 -o match:usage grep --help
	atf_check -s exit:1 grep -m0 foo in
	if [ -c /dev/full ]; then
		atf_check -s exit:2 -e not-empty -x 'grep foo in > /dev/full'
	fi
}

atf_test_case stdin_offset
stdin_offset_head()
{
	atf_set "descr" "Checks what is left on the standard input"
}
stdin_offset_body()
{
	printf '%s\n' a foo b foo c > in
	atf_check -o inline:'foo\nb\nfoo\nc\n' \
	    -x '{ grep -m1 foo; cat; } < in'
	atf_check -o inline:'foo\nb\nfoo\nb\nfoo\nc\n' \
	    -x '{ grep -m1 -A2 foo; cat; } < in'
	atf_check -o inline:'b\nfoo\nc\n' -x '{ grep -q foo; cat; } < in'
	atf_check -o inline:'3:b\n' \
	    -x '{ read x; read x; grep -b b | sed s/6/3/; } < in'
	atf_check -o inline:'foo\nfoo\n' -x '{ grep foo; cat; } < in'
}

atf_test_case output_is_input
output_is_input_head()
{
	atf_set "descr" "Checks that no file is searched that is written to"
}
output_is_input_body()
{
	echo foo > in
	atf_check -s exit:2 -e match:'in: input file is also the output' \
	    -x 'grep foo in >> in'
	atf_check -s exit:2 -e match:'input file is also the output' \
	    -x 'grep foo < in >> in'
	atf_check -x 'grep -q foo in >> in'
	atf_check -o inline:'foo\n' cat in
}

atf_test_case no_wait
no_wait_head()
{
	atf_set "descr" "Checks that lines are shown before more are awaited"
}
no_wait_body()
{
	mkfifo fifo
	grep foo fifo > out &
	exec 3> fifo
	echo foo >&3
	for i in $(jot 100); do
		[ -s out ] && break
		sleep 0.1
	done
	atf_check -o inline:'foo\n' cat out
	exec 3>&-
	wait
}

atf_test_case names
names_head()
{
	atf_set "descr" "Checks when and how file names are printed"
}
names_body()
{
	mkdir d
	echo foo > a
	echo foo > d/b
	atf_check -o inline:'foo\n' grep foo a
	atf_check -o inline:'a:foo\na:foo\n' grep foo a a
	atf_check -o inline:'foo\n' grep -r foo a
	atf_check -o inline:'d/b:foo\n' grep -r foo d
	atf_check -o inline:'foo\n' grep -rh foo d
	atf_check -o inline:'a:foo\n' grep -h -H foo a
	atf_check -o inline:'foo\nfoo\n' grep -H -h foo a a
	atf_check -o inline:'(standard input):foo\na:foo\n' \
	    -x 'grep foo - a < a'
	atf_check -o inline:'x:foo\nd/b:foo\n' \
	    -x 'grep -r --label=x -H foo - d < a'

	atf_check -o inline:'a\0foo\n' grep -HZ foo a
	atf_check -o inline:'a\00001:0:foo\n' grep -Hnb --null foo a
	atf_check -o inline:'a\0' grep -lZ foo a
	atf_check -o inline:'a\00001\n' grep -HcZ foo a
}

atf_test_case context3
context3_head()
{
	atf_set "descr" "Checks groups of lines with context"
}
context3_body()
{
	printf '%s\n' a b foo c d e foo foo f > in
	atf_check -o inline:'b\nfoo\nc\n--\ne\nfoo\nfoo\nf\n' grep -C1 foo in
	atf_check -o inline:'b\nfoo\nc\n--\ne\nfoo\nfoo\nf\n' grep -1 foo in
	atf_check -o inline:'b\nfoo\nc\nd\ne\nfoo\nfoo\nf\n' \
	    grep -A2 -B1 foo in
	# -A and -B are more special than -C, wherever they are.
	atf_check -o inline:'b\nfoo\nc\n--\ne\nfoo\nfoo\nf\n' \
	    grep -A1 -B1 -C5 foo in
	atf_check -o inline:'foo\nc\n==\nfoo\nfoo\nf\n' \
	    grep --group-separator='==' -A1 foo in
	atf_check -o inline:'foo\nc\nfoo\nfoo\nf\n' \
	    grep --no-group-separator -A1 foo in
	atf_check -o inline:'in:a\nin-b\n--\nin:a\nin-b\n' grep -A1 a in in
	atf_check -o inline:'foo\nc\n' \
	    grep -v -B1 -e a -e b -e foo -e d -e e -e f in
	atf_check -o inline:'foo\nc\nd\n' grep -m1 -A2 foo in
	atf_check -o inline:'foo\nfoo\nfoo\n' grep -o -A2 foo in
}

atf_test_case select_files
select_files_head()
{
	atf_set "descr" "Checks --include, --exclude and the like"
}
select_files_body()
{
	mkdir -p t/sub/.hid t/test
	for f in t/a.c t/a.h t/sub/a.c t/sub/.hid/a.c t/test/x; do
		echo foo > $f
	done
	check() {
		local want
		want=$1
		shift
		atf_check -o inline:"$want" -x "grep -rl foo $* | sort"
	}
	check 't/a.c\nt/sub/.hid/a.c\nt/sub/a.c\n' t --include='\*.c'
	check 't/a.h\nt/test/x\n' t --exclude='\*.c'
	check 't/a.c\nt/a.h\nt/test/x\n' t --exclude-dir=sub
	check 't/a.c\nt/a.h\nt/test/x\n' t --exclude-dir=sub/
	check 't/a.c\nt/a.h\nt/sub/a.c\nt/test/x\n' t --exclude-dir='.\*'
	check 't/a.c\nt/a.h\nt/sub/.hid/a.c\nt/test/x\n' t \
	    --exclude=sub/a.c
	# The name of a directory above is not that of the file.
	check 't/a.c\nt/a.h\nt/sub/.hid/a.c\nt/sub/a.c\nt/test/x\n' t \
	    --exclude='\*test\*' --exclude='t'
	check 't/a.c\nt/a.h\nt/test/x\n' t --include-dir=test
	# The last that matches decides, the first says what others get.
	check 't/a.c\n' t --include='\*.c' --exclude-dir=sub
	check 't/a.c\nt/test/x\n' t --exclude='a.\*' --include='\*.c' \
	    --exclude-dir=sub
	check 't/a.h\n' t --include='a.\*' --exclude='\*.c'
	printf '*.c\n\nx\n' > list
	check 't/a.h\n' t --exclude-from=list
	# Arguments are not exempt, except for the current directory.
	check 't/a.h\n' --exclude='\*.c' t/a.c t/a.h
	check '' --exclude-dir=t t
	cd t
	check './a.c\n./a.h\n./sub/a.c\n./test/x\n' --exclude-dir='.\*' .
	check './a.c\n./a.h\n./sub/a.c\n./test/x\n' --exclude-dir='.\*'
}

atf_test_case recurse_special
recurse_special_head()
{
	atf_set "descr" "Checks what -r does with links and FIFOs"
}
recurse_special_body()
{
	mkdir -p d other
	echo foo > d/file
	echo foo > other/x
	ln -s ../other d/dir
	ln -s ../other/x d/link
	ln -s nowhere d/broken
	ln -s d top
	mkfifo d/fifo
	atf_check -o inline:'d/file:foo\n' grep -r foo d
	atf_check -o inline:'top/file:foo\n' grep -r foo top
	atf_check -s exit:1 grep -rp foo top
	atf_check -s exit:2 -e match:d/broken \
	    -o inline:'d/dir/x\nd/file\nd/link\n' \
	    -x 'grep -Rl foo d > out; s=$?; sort out; exit $s'
	atf_check -s exit:2 -e match:nonexistent grep -r foo nonexistent
}

atf_test_case directory
directory_head()
{
	atf_set "descr" "Checks that a directory is an error without -r"
}
directory_body()
{
	mkdir d
	echo foo > a
	echo foo > d/b
	msg='grep: d: Is a directory\n'

	atf_check -s exit:2 -e inline:"$msg" grep foo d
	atf_check -s exit:2 -e inline:"$msg" grep -d read foo d
	atf_check -s exit:2 -e inline:'grep: (standard input): Is a directory\n' \
	    -x 'grep foo < d'

	# The other files are searched, but the status is that of the error.
	atf_check -s exit:2 -o inline:'a:foo\na:foo\n' -e inline:"$msg" \
	    grep foo a d a
	atf_check -s exit:2 -e inline:"$msg" grep bar a d
	atf_check -s exit:2 -o inline:'a:1\n' -e inline:"$msg" grep -c foo a d
	atf_check -s exit:2 -o inline:'a\n' -e inline:"$msg" grep -L bar d a

	# Only -q with a match makes up for it, only -s hides the message.
	atf_check -s exit:0 -e inline:"$msg" grep -q foo d a
	atf_check -s exit:0 grep -q foo a d
	atf_check -s exit:2 -e inline:"$msg" grep -q bar d a
	atf_check -s exit:2 grep -s foo d
	atf_check -s exit:2 -o inline:'a:foo\n' grep -s foo d a
	atf_check -s exit:0 grep -qs foo d a

	# Nothing is wrong if directories are to be skipped or searched.
	atf_check -s exit:1 grep -d skip foo d
	atf_check -s exit:0 -o inline:'a:foo\n' grep -d skip foo d a
	atf_check -s exit:0 -o inline:'d/b:foo\n' grep -d recurse foo d
	atf_check -s exit:0 -o inline:'d/b:foo\n' grep -r foo d
	atf_check -s exit:1 grep -r bar d
}

atf_test_case zgrep_options
zgrep_options_head()
{
	atf_set "descr" "Checks that zgrep(1) takes options as grep(1) does"
	atf_set "require.progs" "gzip zgrep zegrep zfgrep"
}
zgrep_options_body()
{
	printf '%s\n' 'foo bar' foo 'b.r' bar > plain
	cp plain a
	cp plain b
	gzip a
	gzip b
	atf_check -s exit:1 zgrep nothing a.gz
	atf_check -s exit:2 -e match:nonexistent zgrep foo nonexistent
	atf_check -s exit:2 -e match:usage zgrep

	atf_check -o inline:'foo bar\n' zgrep 'foo bar' a.gz
	atf_check -o inline:'foo bar\n' zgrep -e 'foo bar' a.gz
	atf_check -o inline:'foo bar\nfoo\nb.r\n' \
	    zgrep -e 'foo' -e 'b[.]r' a.gz
	atf_check -o inline:'foo\n' zgrep --regexp foo -x a.gz
	echo foo > 'a pattern'
	atf_check -o inline:'foo bar\nfoo\n' zgrep -f 'a pattern' a.gz
	atf_check -o inline:'foo\nb.r\n' zgrep -A 1 -x foo a.gz

	atf_check -o inline:'foo\nb.r\n' zegrep -x 'foo|b[.]r' a.gz
	atf_check -o inline:'b.r\n' zfgrep b.r a.gz

	# Files that are not compressed, and the standard input.
	atf_check -o inline:'a.gz:foo\nplain:foo\n(standard input):foo\n' \
	    -x 'zgrep -x foo a.gz plain - < b.gz'
	atf_check -o inline:'foo\n' -x 'zgrep -x foo < b.gz'
	atf_check -o inline:'a.gz\nb.gz\n' zgrep -l foo a.gz b.gz
	atf_check -o inline:'2:8:foo\n' grep --decompress -nbx foo a.gz

	# More than the pipe holds, when the first line is enough.
	jot 200000 | gzip > c.gz
	atf_check -o inline:'1\n' zgrep -m 1 1 c.gz
	atf_check zgrep -q 1 c.gz
	atf_check -o inline:'200000\n' zgrep -c '' c.gz
}

atf_init_test_cases()
{
	atf_add_test_case basic
	atf_add_test_case binary
	atf_add_test_case recurse
	atf_add_test_case recurse_noarg
	atf_add_test_case recurse_symlink
	atf_add_test_case word_regexps
	atf_add_test_case word_locale
	atf_add_test_case word_in_line
	atf_add_test_case word_in_line_utf8
	atf_add_test_case begin_end
	atf_add_test_case ignore_case
	atf_add_test_case invert
	atf_add_test_case whole_line
	atf_add_test_case negative
	atf_add_test_case context
	atf_add_test_case file_exp
	atf_add_test_case egrep
	atf_add_test_case zgrep
	atf_add_test_case nonexistent
	atf_add_test_case context2
	atf_add_test_case pr_58849
	atf_add_test_case pr_60552
	atf_add_test_case oflag_zerolen
	atf_add_test_case xflag
	atf_add_test_case color
	atf_add_test_case f_file_empty
	atf_add_test_case escmap
	atf_add_test_case egrep_empty_invalid
	atf_add_test_case zerolen
	atf_add_test_case wflag_emptypat
	atf_add_test_case xflag_emptypat
	atf_add_test_case xflag_emptypat_plus
	atf_add_test_case emptyfile
	atf_add_test_case excessive_matches
	atf_add_test_case fgrep_sanity
	atf_add_test_case egrep_sanity
	atf_add_test_case grep_sanity
	atf_add_test_case wv_combo_break
	atf_add_test_case ocolor_metadata
	atf_add_test_case grep_nomatch_flags
	atf_add_test_case badcontext
	atf_add_test_case binary_flags
	atf_add_test_case mmap
	atf_add_test_case matchall
	atf_add_test_case fgrep_multipattern
	atf_add_test_case fgrep_icase
	atf_add_test_case fgrep_oflag
	atf_add_test_case cflag
	atf_add_test_case mflag
	atf_add_test_case mflag_trail_ctx
	atf_add_test_case utf8
	atf_add_test_case not_utf8
	atf_add_test_case word_choice
	atf_add_test_case several
	atf_add_test_case line_ends
	atf_add_test_case many_patterns
	atf_add_test_case long
	atf_add_test_case nul_bytes
	atf_add_test_case status
	atf_add_test_case stdin_offset
	atf_add_test_case output_is_input
	atf_add_test_case no_wait
	atf_add_test_case names
	atf_add_test_case context3
	atf_add_test_case select_files
	atf_add_test_case recurse_special
	atf_add_test_case directory
	atf_add_test_case zgrep_options
}
