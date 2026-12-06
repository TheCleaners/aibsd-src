#!/bin/sh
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
#
# alternatives -- choose which provider the plain names of a group link
# to: /usr/bin/clang -> /etc/alternatives/clang -> the chosen provider's
# file.  See alternatives(8).

set -Ceu

progname=${0##*/}

usage()
{
	exec >&2
	printf 'Usage: %s [-n] [-r root] list [group]\n' "$progname"
	printf '       %s [-n] [-r root] show group\n' "$progname"
	printf '       %s [-n] [-r root] auto group\n' "$progname"
	printf '       %s [-n] [-r root] set group provider\n' "$progname"
	printf '       %s [-n] [-r root] register file\n' "$progname"
	printf '       %s [-n] [-r root] unregister group provider\n' \
	    "$progname"
	printf '       %s [-n] [-r root] update [group]\n' "$progname"
	exit 1
}

root=
nflag=false

while getopts nr: f; do
	case $f in
	n)	nflag=true;;
	r)	root=${OPTARG%/};;
	\?)	usage;;
	esac
done
shift $((OPTIND - 1))
[ $# -ge 1 ] || usage
cmd=$1
shift

# Where providers describe themselves: base's, installed with it, and
# the registered ones (packages'), which register copies.  The choice
# of each group, and the links.
sysdir=/usr/share/alternatives
regdir=/var/db/alternatives/registry
statedir=/var/db/alternatives/state
linkdir=/etc/alternatives

# Scratch files, removed on exit.
tmpdir=$(mktemp -d "${TMPDIR:-/tmp}/alternatives.XXXXXX") || exit 1
trap 'rm -rf "$tmpdir"' EXIT
trap 'exit 1' HUP INT TERM

# With -n, what the command would have changed, so that the changes it
# prints are those it would make: a group's choice, a provider file
# registered, a registered provider removed (group/provider).
nstate_group=
nstate=
nadd=
nadd_name=
ndrop=

error()
{
	echo "$progname:" "$@" >&2
}

die()
{
	error "$@"
	exit 1
}

run()
{
	if $nflag; then
		echo "$@"
	else
		"$@"
	fi
}

# checkname <what> <name>
#
#	Group and provider names are plain words: letters, digits and
#	. _ + -, not starting with a dot.
#
checkname()
{
	case $2 in
	''|.*|*[!A-Za-z0-9._+-]*)
		die "invalid $1 name: $2";;
	esac
}

# providers <group>
#
#	The provider files of a group, base's then the registered ones,
#	each by name; a registered file of the same name as base's is
#	skipped (base's wins).
#
providers()
{
	local f n

	for f in "$root$sysdir/$1"/*; do
		[ -f "$f" ] && printf '%s\n' "$f"
	done
	for f in "$root$regdir/$1"/*; do
		[ -f "$f" ] || continue
		n=${f##*/}
		[ -f "$root$sysdir/$1/$n" ] && continue
		[ "$1/$n" = "$ndrop" ] && continue
		[ -n "$nadd" ] && [ "$1/$n" = "$nadd_name" ] && continue
		printf '%s\n' "$f"
	done
	if [ -n "$nadd" ] && [ "${nadd_name%/*}" = "$1" ]; then
		printf '%s\n' "$nadd"
	fi
}

# groups
#
#	Every group with at least one provider.
#
groups()
{
	local d

	for d in "$root$sysdir"/* "$root$regdir"/*; do
		[ -d "$d" ] && printf '%s\n' "${d##*/}"
	done | sort -u
}

# field <file> <keyword>
#
#	The value of a one-word keyword line of a provider file.
#
field()
{
	awk -v k="$2" '$1 == k { print $2; exit }' "$1"
}

# links <file>
#
#	The "link <path> <target>" lines of a provider file, as
#	"<path> <target>".
#
links()
{
	awk '$1 == "link" && NF == 3 { print $2, $3 }' "$1"
}

# checkfile <file>
#
#	A provider file must name its group, its provider (the file's
#	name), a priority and links of absolute paths whose names
#	(the last components) differ.
#
checkfile()
{
	local f g p pri

	f=$1
	g=$(field "$f" group)
	p=$(field "$f" provider)
	pri=$(field "$f" priority)
	checkname group "$g"
	checkname provider "$p"
	case $pri in
	''|*[!0-9]*)	die "$f: priority must be a number: $pri";;
	esac
	awk -v f="$f" '
		/^[ \t]*(#|$)/ { next }
		$1 == "group" || $1 == "provider" || $1 == "priority" {
			if (NF != 2) { print f ": bad line: " $0; bad = 1 }
			next
		}
		$1 == "link" {
			if (NF != 3 || $2 !~ /^\// || $3 !~ /^\//) {
				print f ": bad link: " $0; bad = 1; next
			}
			n = $2; sub(/.*\//, "", n)
			if (n in seen) {
				print f ": two links named " n; bad = 1
			}
			seen[n] = 1
			next
		}
		{ print f ": unknown line: " $0; bad = 1 }
		END { exit bad }
	' "$f" >&2 || exit 1
}

# choose <group>
#
#	The provider file the group's links follow: the one set, if it
#	is still there, else the one of the highest priority (among
#	equals, the first in the order of providers()).
#
choose()
{
	local g want f p best bestpri pri

	g=$1
	want=
	if [ "$g" = "$nstate_group" ]; then
		want=$nstate
	elif [ -f "$root$statedir/$g" ]; then
		want=$(cat "$root$statedir/$g")
	fi
	best=
	bestpri=-1
	for f in $(providers "$g"); do
		p=${f##*/}
		if [ "$want" != auto ] && [ "$p" = "$want" ]; then
			printf '%s\n' "$f"
			return
		fi
		pri=$(field "$f" priority)
		if [ "$pri" -gt "$bestpri" ]; then
			best=$f
			bestpri=$pri
		fi
	done
	printf '%s\n' "$best"
}

# clashes <group> [<file> ...]
#
#	Fail if the providers of the group (and the files given) link
#	one name (the last component) at different paths: the name's
#	link in /etc/alternatives would serve both.
#
clashes()
{
	local g f

	g=$1
	shift
	for f in $(providers "$g") "$@"; do
		links "$f"
	done | awk '{
		n = $1; sub(/.*\//, "", n)
		if ((n in p) && p[n] != $1) { print n; exit 1 }
		p[n] = $1
	}' >|"$tmpdir/clash" ||
	    die "$g: providers link $(cat "$tmpdir/clash") at different paths"
}

# update_group <group> [<file> ...]
#
#	Make the group's links follow its chosen provider.  Every path
#	any provider of the group links (or a file given, one going
#	away) gets /etc/alternatives/<name> to the chosen provider's
#	file, if that provider has the path and its file is there; else
#	the path's links go.  A path that exists and is not a link into
#	/etc/alternatives is left alone.
#
update_group()
{
	local g chosen f path target name want cur tmp

	g=$1
	shift
	for f in $(providers "$g"); do
		checkfile "$f"
		[ "$(field "$f" group)" = "$g" ] ||
		    die "$f: not of group $g"
		[ "$(field "$f" provider)" = "${f##*/}" ] ||
		    die "$f: provider is not ${f##*/}"
	done
	clashes "$g"
	chosen=$(choose "$g")
	tmp=$tmpdir/links
	: >|"$tmp"
	for f in $(providers "$g") "$@"; do
		links "$f"
	done | sort -u -k1,1 >>"$tmp"
	while read -r path target; do
		name=${path##*/}
		want=
		if [ -n "$chosen" ]; then
			want=$(links "$chosen" |
			    awk -v p="$path" '$1 == p { print $2; exit }')
		fi
		if [ -n "$want" ] && [ ! -e "$root$want" ] &&
		    [ ! -h "$root$want" ]; then
			want=
		fi
		if [ -z "$want" ]; then
			if [ -h "$root$linkdir/$name" ]; then
				run rm -f "$root$linkdir/$name"
			fi
			if [ -h "$root$path" ] &&
			    [ "$(readlink "$root$path")" = "$linkdir/$name" ]
			then
				run rm -f "$root$path"
			fi
			continue
		fi
		cur=
		if [ -h "$root$linkdir/$name" ]; then
			cur=$(readlink "$root$linkdir/$name")
		fi
		if [ "$cur" != "$want" ]; then
			[ -d "$root$linkdir" ] || run mkdir -p "$root$linkdir"
			run ln -sfn "$want" "$root$linkdir/$name"
		fi
		if [ -h "$root$path" ]; then
			if [ "$(readlink "$root$path")" != "$linkdir/$name" ]
			then
				error "$path: a link elsewhere; left alone"
			fi
		elif [ -e "$root$path" ]; then
			error "$path: not a link; left alone"
		else
			run ln -s "$linkdir/$name" "$root$path"
		fi
	done <"$tmp"
}

# setstate <group> <auto|provider>
#
setstate()
{
	if $nflag; then
		echo "echo $2 >$root$statedir/$1"
		nstate_group=$1
		nstate=$2
		return
	fi
	[ -d "$root$statedir" ] || mkdir -p "$root$statedir"
	printf '%s\n' "$2" >|"$root$statedir/$1"
}

case $cmd in
list)
	[ $# -le 1 ] || usage
	if [ $# -eq 1 ]; then
		checkname group "$1"
		set -- "$1"
	else
		set -- $(groups)
	fi
	for g; do
		chosen=$(choose "$g")
		for f in $(providers "$g"); do
			mark=' '
			[ "$f" = "$chosen" ] && mark='*'
			printf '%s %s %s %s\n' "$mark" "$g" "${f##*/}" \
			    "$(field "$f" priority)"
		done
	done
	;;
show)
	[ $# -eq 1 ] || usage
	checkname group "$1"
	want=auto
	[ -f "$root$statedir/$1" ] && want=$(cat "$root$statedir/$1")
	chosen=$(choose "$1")
	[ -n "$chosen" ] || die "$1: no providers"
	printf 'group %s: %s, following %s\n' "$1" "$want" "${chosen##*/}"
	links "$chosen" | while read -r path target; do
		printf '%s -> %s\n' "$path" "$target"
	done
	;;
auto)
	[ $# -eq 1 ] || usage
	checkname group "$1"
	setstate "$1" auto
	update_group "$1"
	;;
set)
	[ $# -eq 2 ] || usage
	checkname group "$1"
	checkname provider "$2"
	found=false
	for f in $(providers "$1"); do
		[ "${f##*/}" = "$2" ] && found=true
	done
	$found || die "$1: no provider $2"
	setstate "$1" "$2"
	update_group "$1"
	;;
register)
	[ $# -eq 1 ] || usage
	checkfile "$1"
	g=$(field "$1" group)
	p=$(field "$1" provider)
	[ -f "$root$sysdir/$g/$p" ] && die "$g: $p is base's"
	# The file as it would be registered, in place of one registered
	# before under its name.
	mkdir "$tmpdir/add"
	cp "$1" "$tmpdir/add/$p"
	nadd=$tmpdir/add/$p
	nadd_name=$g/$p
	clashes "$g"
	run mkdir -p "$root$regdir/$g"
	run cp "$1" "$root$regdir/$g/$p"
	$nflag || nadd=
	update_group "$g"
	;;
unregister)
	[ $# -eq 2 ] || usage
	checkname group "$1"
	checkname provider "$2"
	[ -f "$root$regdir/$1/$2" ] || die "$1: $2 is not registered"
	# Its links, to take away those no other provider has.
	gone=$tmpdir/gone
	cat "$root$regdir/$1/$2" >|"$gone"
	run rm -f "$root$regdir/$1/$2"
	$nflag && ndrop=$1/$2
	update_group "$1" "$gone"
	;;
update)
	[ $# -le 1 ] || usage
	if [ $# -eq 1 ]; then
		checkname group "$1"
		set -- "$1"
	else
		set -- $(groups)
	fi
	for g; do
		update_group "$g"
	done
	;;
*)
	usage
	;;
esac
