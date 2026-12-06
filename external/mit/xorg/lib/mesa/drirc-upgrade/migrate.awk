#	$NetBSD$
#
# migrate.awk -- reduce an /etc/drirc from before Mesa 26 to the
# administrator's own settings.  Run by postinstall(8):
#
#	awk -v out=NEWFILE -f migrate.awk \
#	    kind=gone gone kind=shipped shipped-defaults.conf \
#	    kind=new /usr/X11R7/share/drirc.d/*.conf kind=old /etc/drirc
#
# Every option of the old file, in its device and application or engine,
# is one entry, and is
#	dropped	if it is a default NetBSD once installed there (the same
#		value in the same device and application), or the same
#		as Mesa 26's own default there;
#	removed	if its driver or option is one Mesa 26 no longer has;
#	renamed	if Mesa 26 has the option under another name;
#	kept	otherwise.
# Prints what it does to each entry it does not drop silently, writes
# what is left to NEWFILE, and exits
#	0  nothing to change	3  NEWFILE written	4  nothing left
#	2  the old file is not understood; leave it alone.
# The entries kept stay in the old file's order, as Mesa applies them
# in order and the last that matches wins; comments and the layout are
# not kept, and a file of comments alone counts as nothing left.
# postinstall keeps the old file next to the new one.

function fail(why) {
	printf("%s: %s\n", FILENAME, why)
	bad = 1
}

# Sort the attributes "n=v" in a[1..n] by name (insertion sort).
function sortattrs(a, n,    i, j, t) {
	for (i = 2; i <= n; i++) {
		t = a[i]
		for (j = i - 1; j > 0 && a[j] > t; j--)
			a[j + 1] = a[j]
		a[j + 1] = t
	}
}

# Parse one tag's inside ("option name=\"x\" value=\"y\"/") into tname,
# tattrs (the attributes, canonical: sorted, double-quoted, one space
# apart), tclose (a </end tag>) and tempty (an <empty/> one).  Sets
# attr[] by name.
function parsetag(s,    n, a, i, nm, v, q) {
	split("", attr)
	tclose = tempty = 0
	if (s ~ /^\//) {
		tclose = 1
		s = substr(s, 2)
	}
	if (s ~ /\/$/) {
		tempty = 1
		s = substr(s, 1, length(s) - 1)
	}
	if (!match(s, /^[A-Za-z_][-A-Za-z0-9_.:]*/))
		return 0
	tname = substr(s, 1, RLENGTH)
	s = substr(s, RLENGTH + 1)
	n = 0
	for (;;) {
		sub(/^[ \t\r\n]+/, "", s)
		if (s == "")
			break
		if (!match(s, /^[A-Za-z_][-A-Za-z0-9_.:]*[ \t\r\n]*=[ \t\r\n]*/))
			return 0
		nm = substr(s, 1, RLENGTH)
		sub(/[ \t\r\n]*=.*/, "", nm)
		s = substr(s, RLENGTH + 1)
		q = substr(s, 1, 1)
		if (q != "\"" && q != "'")
			return 0
		i = index(substr(s, 2), q)
		if (i == 0)
			return 0
		v = substr(s, 2, i - 1)
		s = substr(s, i + 2)
		if (v ~ /"/)
			return 0
		attr[nm] = v
		a[++n] = nm "=\"" v "\""
	}
	sortattrs(a, n)
	tattrs = ""
	for (i = 1; i <= n; i++)
		tattrs = tattrs (i > 1 ? " " : "") a[i]
	return 1
}

# Parse a whole drirc text; for each option call entry() with the
# device's and the section's canonical tags.
function parse(text, what,    i, j, rest, depth, dev, sec, tag) {
	depth = 0
	rest = text
	while (rest != "") {
		i = index(rest, "<")
		if (i == 0) {
			if (rest !~ /^[ \t\r\n]*$/)
				fail("text outside the elements")
			break
		}
		if (i > 1 && substr(rest, 1, i - 1) !~ /^[ \t\r\n]*$/) {
			fail("text outside the elements")
			return
		}
		rest = substr(rest, i)
		if (substr(rest, 1, 4) == "<!--") {
			j = index(rest, "-->")
			if (j == 0) {
				fail("unterminated comment")
				return
			}
			rest = substr(rest, j + 3)
			continue
		}
		if (substr(rest, 1, 9) == "<!DOCTYPE") {
			# With an internal subset, it ends at "]>".
			j = index(rest, ">")
			i = index(rest, "[")
			if (i > 0 && i < j) {
				j = index(rest, "]")
				if (j > 0)
					j += index(substr(rest, j), ">") - 1
			}
			if (j <= 0) {
				fail("unterminated DOCTYPE")
				return
			}
			rest = substr(rest, j + 1)
			continue
		}
		if (substr(rest, 1, 2) == "<?" || substr(rest, 1, 2) == "<!") {
			j = index(rest, ">")
			if (j == 0) {
				fail("unterminated declaration")
				return
			}
			rest = substr(rest, j + 1)
			continue
		}
		j = index(rest, ">")
		if (j == 0) {
			fail("unterminated tag")
			return
		}
		tag = substr(rest, 2, j - 2)
		rest = substr(rest, j + 1)
		gsub(/^[ \t\r\n]+|[ \t\r\n]+$/, "", tag)
		if (!parsetag(tag)) {
			fail("cannot read <" tag ">")
			return
		}
		if (tclose) {
			if (depth == 0 || stack[depth] != tname) {
				fail("</" tname "> does not close an element")
				return
			}
			depth--
			continue
		}
		if (tname == "driconf" && depth == 0) {
		} else if (tname == "device" && depth == 1) {
			dev = tattrs
			if (what == "old")
				devdriver[dev] = attr["driver"]
		} else if ((tname == "application" || tname == "engine") &&
		    depth == 2) {
			sec = tname (tattrs != "" ? " " tattrs : "")
		} else if (tname == "option" && depth == 3) {
			if (!("name" in attr) || !("value" in attr)) {
				fail("an option without name or value")
				return
			}
			entry(what, dev, sec, attr["name"], attr["value"])
		} else {
			fail("<" tname "> not understood here")
			return
		}
		if (!tempty)
			stack[++depth] = tname
	}
	if (depth != 0)
		fail("<" stack[depth] "> not closed")
}

function entry(what, dev, sec, name, value,    k) {
	k = dev SUBSEP sec SUBSEP name SUBSEP value
	if (what == "shipped")
		shipped[k] = 1
	else if (what == "new")
		newdef[k] = 1
	else {
		n_old++
		odev[n_old] = dev
		osec[n_old] = sec
		oname[n_old] = name
		ovalue[n_old] = value
	}
}

function flush() {
	if (curfile != "" && curkind != "gone")
		parse(curtext, curkind)
	curtext = ""
}

FNR == 1 {
	flush()
	curfile = FILENAME
	curkind = kind
	if (kind == "old")
		oldfile = FILENAME
}

kind == "gone" {
	if ($1 == "driver")
		gonedriver[$2] = 1
	else if ($1 == "option")
		goneoption[$2] = 1
	else if ($1 == "rename")
		rename[$2] = $3
	next
}

{
	curtext = curtext $0 "\n"
}

function show(i) {
	return "<option name=\"" oname[i] "\" value=\"" ovalue[i] \
	    "\"> in <device" (odev[i] != "" ? " " odev[i] : "") \
	    "> <" osec[i] ">"
}

END {
	flush()
	if (bad)
		exit 2
	# An empty old file never starts a record: nothing in it.
	if (oldfile == "")
		exit 4
	changed = 0
	for (i = 1; i <= n_old; i++) {
		k = odev[i] SUBSEP osec[i] SUBSEP oname[i] SUBSEP ovalue[i]
		drv = devdriver[odev[i]]
		keep[i] = 0
		if (k in shipped) {
			n_default++
		} else if (drv != "" && (drv in gonedriver)) {
			print "remove " show(i) ": Mesa 26 has no driver " drv
			n_removed++
		} else if (oname[i] in goneoption) {
			print "remove " show(i) ": Mesa 26 has no option " \
			    oname[i]
			n_removed++
		} else {
			was = ""
			if (oname[i] in rename) {
				was = show(i) " to " rename[oname[i]]
				oname[i] = rename[oname[i]]
				n_renamed++
				k = odev[i] SUBSEP osec[i] SUBSEP oname[i] \
				    SUBSEP ovalue[i]
			}
			if (k in newdef) {
				n_samedef++
			} else {
				print (was != "" ? "rename " was : "keep   " show(i))
				keep[i] = 1
				n_kept++
			}
		}
	}
	if (n_default)
		print "drop   " n_default " old defaults"
	if (n_samedef)
		print "drop   " n_samedef " entries the same as Mesa 26's defaults"
	if (n_kept == 0)
		exit 4
	if (n_kept == n_old && n_renamed == 0)
		exit 0

	# What is kept, in order; a run of entries of one device and
	# section stays in one element.
	print "<?xml version=\"1.0\" standalone=\"yes\"?>" > out
	print "<!-- Local settings, overriding Mesa's defaults in" > out
	print "     /usr/X11R7/share/drirc.d. -->" > out
	print "<driconf>" > out
	pdev = psec = ""
	open_ = 0
	for (i = 1; i <= n_old; i++) {
		if (!keep[i])
			continue
		if (open_ && (odev[i] != pdev || osec[i] != psec)) {
			split(psec, w, " ")
			print "        </" w[1] ">" > out
			if (odev[i] != pdev)
				print "    </device>" > out
		}
		if (!open_ || odev[i] != pdev)
			print "    <device" (odev[i] != "" ? " " odev[i] : "") \
			    ">" > out
		if (!open_ || odev[i] != pdev || osec[i] != psec)
			print "        <" osec[i] ">" > out
		print "            <option name=\"" oname[i] "\" value=\"" \
		    ovalue[i] "\" />" > out
		pdev = odev[i]
		psec = osec[i]
		open_ = 1
	}
	split(psec, w, " ")
	print "        </" w[1] ">" > out
	print "    </device>" > out
	print "</driconf>" > out
	close(out)
	exit 3
}
