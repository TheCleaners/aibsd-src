#!/usr/bin/env python3
#	$NetBSD$

#
# Copyright (c) 2026 The aiBSD contributors
# All rights reserved.
#
# SPDX-License-Identifier: BSD-2-Clause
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
# THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
# ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
# IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
# ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
# FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
# DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
# OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
# HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
# LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
# OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
# SUCH DAMAGE.
#

"""
Add the stand-alone month names (altmon, abaltmon) to the LC_TIME
sources, for ALTMON_n, ABALTMON_n and strftime %OB, %Ob.

Run at import time only, by hand; the build never runs it:

	python3 -I gen_altmon.py [-n] *.UTF-8.src
	nbmake update-converted

The names come from Unicode CLDR through Babel (pip/dist "babel"): the
Gregorian stand-alone month names, wide and abbreviated.  MON and ABMON
are the forms used in a date (CLDR's format context, the genitive in
many languages); a file that has the stand-alone forms there gets the
format forms instead, and the stand-alone forms move to ALTMON.  Where CLDR
has no stand-alone form of its own (it equals the format form), the
file's existing mon/abmon lines are repeated, so that languages without
the distinction keep ALTMON == MON exactly.  Fake test locales (x1_*)
and locales Babel does not know repeat mon/abmon too.  -n prints what
would change without writing.
"""

import os
import sys

import babel
from babel.core import get_cldr_version

ALT_HDR = "# Long month names, stand-alone (altmon)"
ABALT_HDR = "# Short month names, stand-alone (abaltmon)"


def section(lines, name):
	"""Values of the section whose header ends in (name)."""
	for i, l in enumerate(lines):
		if l.startswith("#") and l.rstrip().endswith("(%s)" % name):
			j = i + 1
			while j < len(lines) and lines[j].startswith("#"):
				j += 1
			return lines[j:j + 12]
	raise ValueError("no (%s) section" % name)


def replace(lines, name, values):
	for i, l in enumerate(lines):
		if l.startswith("#") and l.rstrip().endswith("(%s)" % name):
			j = i + 1
			while lines[j].startswith("#"):
				j += 1
			lines[j:j + 12] = values
			return


def cldr(locname):
	if locname.startswith("x1_"):
		return None
	try:
		loc = babel.Locale.parse(locname.replace("no_NO", "nb_NO"))
	except (babel.UnknownLocaleError, ValueError):
		return None
	m = loc.months
	return [[m[ctx][width][k] for k in range(1, 13)]
	    for ctx in ("format", "stand-alone")
	    for width in ("wide", "abbreviated")]


def main(argv):
	dry = False
	if argv and argv[0] == "-n":
		dry, argv = True, argv[1:]
	for path in argv:
		locname = os.path.basename(path).split(".")[0]
		with open(path, encoding="utf-8") as f:
			lines = f.read().split("\n")
		# drop an earlier run's sections
		if ALT_HDR in lines:
			start = lines.index(ALT_HDR) - 1
			end = lines.index("# EOF")
			lines = lines[:start] + lines[end:]
		mon, abmon = section(lines, "mon"), section(lines, "abmon")
		alt, abalt = mon, abmon
		c = cldr(locname)
		if c is not None:
			fwide, fabbr, swide, sabbr = c
			if swide != fwide:
				alt = swide
				# MON is the form used in dates: a file
				# that has the stand-alone form there gets
				# the format form.
				if mon == swide:
					print("%s: mon %s" % (locname,
					    " ".join(fwide)))
					mon = fwide
					replace(lines, "mon", mon)
			if sabbr != fabbr:
				abalt = sabbr
				if abmon == sabbr:
					print("%s: abmon %s" % (locname,
					    " ".join(fabbr)))
					abmon = fabbr
					replace(lines, "abmon", abmon)
		if alt != mon or abalt != abmon:
			print("%s: %s%s" % (locname,
			    "altmon " + " ".join(alt) if alt != mon else "",
			    " abaltmon " + " ".join(abalt) if abalt != abmon else ""))
		eof = lines.index("# EOF")
		add = ["#", ALT_HDR, "#"] + alt + ["#", ABALT_HDR, "#"] + abalt
		lines = lines[:eof] + add + lines[eof:]
		if not dry:
			with open(path, "w", encoding="utf-8") as f:
				f.write("\n".join(lines))
	print("CLDR %s (Babel %s)" % (get_cldr_version(), babel.__version__),
	    file=sys.stderr)


if __name__ == "__main__":
	main(sys.argv[1:])
