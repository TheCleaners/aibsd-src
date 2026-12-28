#!/bin/sh
#
# Maintain the firmware of the DRM drivers, which comes from Linux's
# linux-firmware repository, a submodule here (dist, pinned at a commit;
# FIRMWARESRCDIR elsewhere): the build installs exactly the files the
# drivers can load.
#
#   firmware.sh lists MODOBJDIR...
#	Read the names each driver declares (MODULE_FIRMWARE, kept in
#	section linux_firmware of the modules) out of the built modules
#	under each module object directory (one per architecture), into
#	<driver>/DECLARED.
#
#   firmware.sh resolve [LINUXFW]
#	Resolve DECLARED against linux-firmware (default: dist), its WHENCE
#	links included, minus <driver>/EXCLUDE, into <driver>/FIRMWARE.
#	Run it after either changes: a driver update, a new dist commit.
#	Declared names linux-firmware lacks go to <driver>/MISSING.
#
#   firmware.sh sets [SRCDIR]
#	Make the set lists and the mtree specification of SRCDIR
#	(default: this tree) follow FIRMWARE: entries no longer installed
#	are marked obsolete (removed on upgrade), new ones go to gpufw.
#	Run it after resolve.
#
#   firmware.sh setlist
#	Print the gpufw set list lines for the installed files.
#
# FIRMWARE lines are "name" for a file and "name target relative" for a
# link: paths in linux-firmware, and the target relative to the link.
# Installed files are xz-compressed (firmload(9) decompresses), links
# installed as symbolic links.

set -eu

DRIVERS="amdgpu i915 radeon nouveau"
here=$(cd "$(dirname "$0")" && pwd)

die() { echo "firmware.sh: $*" >&2; exit 1; }

# Licence file of each driver's firmware in linux-firmware.
licence() {
	case $1 in
	amdgpu)		echo LICENSES/LICENSE.amdgpu;;
	i915)		echo LICENSES/LICENSE.i915;;
	radeon)		echo LICENSES/LICENSE.radeon;;
	nouveau)	echo LICENSES/LICENCE.nvidia;;
	esac
}

cmd_lists() {
	[ $# -ge 1 ] || die "usage: lists MODOBJDIR..."
	: "${OBJCOPY:=objcopy}"
	sec=$(mktemp)
	for d in $DRIVERS; do
		for o in "$@"; do
			case $d in
			i915)	m=i915drmkms;;
			*)	m=$d;;
			esac
			k=$o/$m/$m.kmod
			[ -f "$k" ] || die "$k: no such module"
			"$OBJCOPY" -O binary -j linux_firmware "$k" "$sec"
			tr '\0' '\n' < "$sec"
		done | grep . | LC_ALL=C sort -u > "$here/$d/DECLARED"
		echo "$d: $(wc -l < "$here/$d/DECLARED") names"
	done
	rm -f "$sec"
}

# resolve LINUXFW NAME: print the file a name stands for in linux-firmware
# (following WHENCE links, which may name directories), or nothing.
resolve() {
	awk -v fw="$1" -v name="$2" '
	function norm(p,   n, a, out, i, k) {
		n = split(p, a, "/"); k = 0
		for (i = 1; i <= n; i++) {
			if (a[i] == "" || a[i] == ".") continue
			if (a[i] == "..") { if (k > 0) k--; continue }
			out[++k] = a[i]
		}
		p = ""
		for (i = 1; i <= k; i++) p = p (i > 1 ? "/" : "") out[i]
		return p
	}
	function dirname(p) { sub(/\/[^\/]*$/, "", p); return p }
	/^Link: / {
		l = $2; t = $4
		link[l] = norm(dirname(l) "/" t)
	}
	END {
		for (depth = 0; depth < 8; depth++) {
			if ((getline line < (fw "/" name)) >= 0) {
				close(fw "/" name); print name; exit
			}
			found = 0
			for (l in link) {
				if (name == l || index(name, l "/") == 1) {
					name = link[l] substr(name, length(l) + 1)
					found = 1; break
				}
			}
			if (!found) exit
		}
	}' "$1/WHENCE"
}

cmd_resolve() {
	[ $# -le 1 ] || die "usage: resolve [LINUXFW]"
	fw=$(cd "${1:-$here/dist}" && pwd)
	[ -f "$fw/WHENCE" ] || die "$fw: not a linux-firmware checkout"
	for d in $DRIVERS; do
		out=$here/$d/FIRMWARE; : > "$out.new"
		ex=$here/$d/EXCLUDE
		while read -r n; do
			if [ -f "$ex" ] && echo "$n" | grep -qf "$ex"; then
				continue
			fi
			t=$(resolve "$fw" "$n")
			[ -n "$t" ] || continue
			if [ "$t" = "$n" ]; then
				echo "$n"
			else
				echo "$n $t"; echo "$t"
			fi
		done < "$here/$d/DECLARED" | LC_ALL=C sort -u > "$out.new"
		# A name that is a file is not also a link; a link gets the
		# path of its target relative to its own directory.
		awk 'NF == 1 { f[$1] = 1 } { l[NR] = $0; k[NR] = $1; n[NR] = NF }
		    function rel(from, to,   a, b, na, nb, i, j, r) {
			na = split(from, a, "/"); nb = split(to, b, "/")
			for (i = 1; i < na && i < nb && a[i] == b[i]; i++) ;
			r = ""
			for (j = i; j < na; j++) r = r "../"
			for (j = i; j <= nb; j++) r = r b[j] (j < nb ? "/" : "")
			return r
		    }
		    END { for (i = 1; i <= NR; i++) {
			if (n[i] == 1) print l[i]
			else if (!(k[i] in f)) {
				split(l[i], x, " ")
				print x[1], x[2], rel(x[1], x[2])
			}
		    } }' "$out.new" > "$out"
		rm -f "$out.new"
		# Declared, not excluded, and not found: optional files, or
		# newer than this linux-firmware.
		missing=$( { awk '{ print $1 }' "$out"; if [ -f "$ex" ]; then
		    grep -f "$ex" "$here/$d/DECLARED" || true; fi; } |
		    LC_ALL=C sort -u | comm -13 - "$here/$d/DECLARED" |
		    tee "$here/$d/MISSING.tmp" | wc -l)
		if [ "$missing" -gt 0 ]; then
			mv "$here/$d/MISSING.tmp" "$here/$d/MISSING"
		else
			rm -f "$here/$d/MISSING.tmp" "$here/$d/MISSING"
		fi
		echo "$d: $(awk 'NF == 1' "$out" | wc -l) files," \
		    "$(awk 'NF == 3' "$out" | wc -l) links, $missing not in" \
		    "linux-firmware"
	done
}

# The installed paths, one per line: "path flag" for files (flag: the
# MK*FIRMWARE option, as set lists spell it), "path" for directories.
installed() {
	for d in $DRIVERS; do
		case $d in
		amdgpu)		flag=amdgpufirmware;;
		i915)		flag=i915firmware;;
		radeon)		flag=radeonfirmware;;
		nouveau)	flag=nouveaufirmware;;
		esac
		{
			awk -v d="$d" '{
				n = $1
				if (index(n, d "/") == 1) n = substr(n, length(d) + 2)
				print n ".xz"
			}' "$here/$d/FIRMWARE"
			basename "$(licence "$d")"
		} | awk -v d="./libdata/firmware/$d" -v flag="$flag" '{
			n = split($0, c, "/"); p = d; print p
			for (i = 1; i < n; i++) { p = p "/" c[i]; print p }
			print d "/" $0, flag
		}'
	done | awk '!seen[$1]++' | LC_ALL=C sort
}

cmd_setlist() {
	installed | awk 'NF == 2 { print $1 "\tbase-gpufw\t" $2; next }
	    { print $1 "\tbase-gpufw" }'
}

# The set lists and the mtree specification follow the installed files:
# entries of the drivers' directories that remain are kept where they
# are, the others marked obsolete, new ones added to the gpufw set.
cmd_sets() {
	src=$(cd "${1:-$here/../..}" && pwd)
	lists=$src/distrib/sets/lists
	mtree=$src/etc/mtree/NetBSD.dist.base
	inst=$(mktemp); installed > "$inst"
	re='^[.]/libdata/firmware/(amdgpu|i915|radeon|nouveau)(/|$)'
	for l in "$lists"/*/mi "$lists"/*/md.*; do
		[ -f "$l" ] || continue
		awk -v re="$re" -v inst="$inst" '
		BEGIN { while ((getline x < inst) > 0) { split(x, f, " "); want[f[1]] = 1 } }
		/^#/ || NF == 0 || $1 !~ re || $2 == "base-obsolete" { print; next }
		want[$1] { print; next }
		{ print $1 "\tbase-obsolete\tobsolete" }' "$l" > "$l.new"
		cmp -s "$l" "$l.new" && rm "$l.new" || mv "$l.new" "$l"
	done
	# New paths, into the gpufw set.
	have=$(mktemp)
	cat "$lists"/*/mi "$lists"/*/md.* 2>/dev/null |
	    awk '!/^#/ && NF > 0 && $2 != "base-obsolete" { print $1 }' |
	    LC_ALL=C sort -u > "$have"
	g=$lists/gpufw/mi
	{
		awk '/^#/' "$g"
		{
			awk '!/^#/ && NF > 0' "$g"
			awk 'NF == 2 { print $1 "\tbase-gpufw\t" $2; next }
			    { print $1 "\tbase-gpufw" }' "$inst" |
			    awk -v have="$have" '
			    BEGIN { while ((getline x < have) > 0) h[x] = 1 }
			    !h[$1]'
		} | LC_ALL=C sort -k1,1 -u
	} > "$g.new" && mv "$g.new" "$g"
	# The directories, in the mtree specification: the firmware
	# directories, sorted, where the first of them was.
	awk -v re="$re" -v inst="$inst" '
	BEGIN {
		while ((getline x < inst) > 0)
			if (split(x, f, " ") == 1) print f[1] > "/dev/stderr"
	}
	$1 ~ /^\.\/libdata\/firmware\// {
		if ($1 !~ re) print $1 > "/dev/stderr"
		if (!at) { at = 1; print "@FIRMWARE@" }
		next
	}
	{ print }' "$mtree" > "$mtree.rest" 2> "$mtree.fw"
	LC_ALL=C sort -u "$mtree.fw" | grep -v '^\./libdata/firmware$' > "$mtree.fws"
	awk -v fws="$mtree.fws" '
	$0 == "@FIRMWARE@" { while ((getline x < fws) > 0) print x; next }
	{ print }' "$mtree.rest" > "$mtree"
	rm -f "$mtree.rest" "$mtree.fw" "$mtree.fws"
	rm -f "$inst" "$have"
}

[ $# -ge 1 ] || die "usage: firmware.sh lists|resolve|sets|setlist ..."
c=$1; shift
case $c in
lists|resolve|setlist|sets) cmd_$c "$@";;
*) die "unknown command $c";;
esac
