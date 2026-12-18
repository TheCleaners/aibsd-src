/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * The gettext family: in libc (this test links nothing else for it),
 * the locale named by setlocale/uselocale or a locale object decides
 * the catalog, the *_l forms, and concurrent lookups in different
 * locales.
 */

#include <sys/stat.h>

#include <atf-c.h>
#include <errno.h>
#include <libintl.h>
#include <locale.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define	DOMAIN	"t_gettext"

struct msg {
	const char *id;		/* "a\0b" for plurals: give idlen */
	size_t idlen;
	const char *str;
	size_t strlen;
};


static int
cmpmsg(const void *a, const void *b)
{
	const struct msg *x = a, *y = b;

	return strcmp(x->id, y->id);
}

/* Write a GNU .mo file (revision 0, no hash table) at dir/lang/cat/. */
static void
write_mo(const char *lang, const char *cat, const char *charset,
    const char *(*pairs)[2], size_t npairs, int plural)
{
	struct msg m[16];
	char path[1024], header[256];
	uint32_t hdr[7], ent[2];
	size_t n = 0, i, off;
	FILE *fp;

	snprintf(header, sizeof(header),
	    "Content-Type: text/plain; charset=%s\n%s", charset,
	    plural ? "Plural-Forms: nplurals=2; plural=(n != 1);\n" : "");
	m[n].id = "";
	m[n].idlen = 0;
	m[n].str = strdup(header);
	m[n].strlen = strlen(header);
	n++;
	for (i = 0; i < npairs; i++, n++) {
		m[n].id = pairs[i][0];
		m[n].idlen = strlen(pairs[i][0]);
		m[n].str = pairs[i][1];
		m[n].strlen = strlen(pairs[i][1]);
	}
	if (plural) {
		static const char id[] = "file\0files";
		static const char str[] = "Datei\0Dateien";

		m[n].id = id;
		m[n].idlen = sizeof(id) - 1;
		m[n].str = str;
		m[n].strlen = sizeof(str) - 1;
		n++;
	}
	qsort(m, n, sizeof(m[0]), cmpmsg);

	snprintf(path, sizeof(path), "loc/%s", lang);
	(void)mkdir("loc", 0755);
	(void)mkdir(path, 0755);
	snprintf(path, sizeof(path), "loc/%s/%s", lang, cat);
	(void)mkdir(path, 0755);
	snprintf(path, sizeof(path), "loc/%s/%s/" DOMAIN ".mo", lang, cat);
	ATF_REQUIRE_MSG((fp = fopen(path, "w")) != NULL, "%s", path);

	hdr[0] = 0x950412de;
	hdr[1] = 0;
	hdr[2] = (uint32_t)n;
	hdr[3] = sizeof(hdr);
	hdr[4] = (uint32_t)(sizeof(hdr) + n * sizeof(ent));
	hdr[5] = 0;
	hdr[6] = 0;
	fwrite(hdr, sizeof(hdr), 1, fp);
	off = sizeof(hdr) + 2 * n * sizeof(ent);
	for (i = 0; i < n; i++) {
		ent[0] = (uint32_t)m[i].idlen;
		ent[1] = (uint32_t)off;
		fwrite(ent, sizeof(ent), 1, fp);
		off += m[i].idlen + 1;
	}
	for (i = 0; i < n; i++) {
		ent[0] = (uint32_t)m[i].strlen;
		ent[1] = (uint32_t)off;
		fwrite(ent, sizeof(ent), 1, fp);
		off += m[i].strlen + 1;
	}
	for (i = 0; i < n; i++)
		fwrite(m[i].id, m[i].idlen + 1, 1, fp);
	for (i = 0; i < n; i++)
		fwrite(m[i].str, m[i].strlen + 1, 1, fp);
	ATF_REQUIRE(fclose(fp) == 0);
}

static const char *de[][2] = { { "hello", "Hallo" }, { "bye", "Tsch\xc3\xbc\xc3\x9f" } };
static const char *fr[][2] = { { "hello", "Bonjour" }, { "bye", "Au revoir" } };
static const char *de_time[][2] = { { "hello", "Hallo Zeit" } };
/* catalog in ISO 8859-1: "bye" is "Tsch\xfc\xdf" */
static const char *de_latin1[][2] = { { "bye", "Tsch\xfc\xdf" } };

static void
setup(void)
{
	char cwd[1024], dir[1100];

	/* found through the shorter names "de" and "fr" */
	write_mo("de", "LC_MESSAGES", "UTF-8", de, 2, 1);
	write_mo("de", "LC_TIME", "UTF-8", de_time, 1, 0);
	write_mo("fr", "LC_MESSAGES", "UTF-8", fr, 2, 0);
	ATF_REQUIRE(getcwd(cwd, sizeof(cwd)) != NULL);
	snprintf(dir, sizeof(dir), "%s/loc", cwd);
	ATF_REQUIRE(bindtextdomain(DOMAIN, dir) != NULL);
	ATF_REQUIRE_STREQ(textdomain(DOMAIN), DOMAIN);
	ATF_REQUIRE(unsetenv("LANGUAGE") == 0);
}

static locale_t
mklocale(const char *name)
{
	locale_t loc;

	loc = newlocale(LC_ALL_MASK, name, (locale_t)0);
	if (loc == (locale_t)0)
		atf_tc_skip("locale %s not installed", name);
	return loc;
}

ATF_TC(c_locale);
ATF_TC_HEAD(c_locale, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "The C and POSIX locales give the msgid back, whatever the "
	    "environment says");
}
ATF_TC_BODY(c_locale, tc)
{

	setup();
	ATF_REQUIRE(setenv("LANGUAGE", "de", 1) == 0);
	ATF_REQUIRE(setenv("LANG", "de_DE.UTF-8", 1) == 0);
	ATF_REQUIRE(setenv("LC_ALL", "de_DE.UTF-8", 1) == 0);
	ATF_CHECK_STREQ(gettext("hello"), "hello");
	ATF_CHECK_STREQ(ngettext("file", "files", 2), "files");
	ATF_REQUIRE(setlocale(LC_ALL, "POSIX") != NULL);
	ATF_CHECK_STREQ(gettext("hello"), "hello");
	ATF_CHECK_STREQ(dgettext(DOMAIN, "hello"), "hello");
}

ATF_TC(setlocale_selects);
ATF_TC_HEAD(setlocale_selects, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "setlocale picks the catalog; plurals; dcgettext categories");
}
ATF_TC_BODY(setlocale_selects, tc)
{

	setup();
	if (setlocale(LC_ALL, "de_DE.UTF-8") == NULL)
		atf_tc_skip("locale de_DE.UTF-8 not installed");
	ATF_CHECK_STREQ(gettext("hello"), "Hallo");
	ATF_CHECK_STREQ(gettext("unknown"), "unknown");
	ATF_CHECK_STREQ(dgettext(DOMAIN, "bye"), "Tsch\xc3\xbc\xc3\x9f");
	ATF_CHECK_STREQ(dgettext("no_such_domain", "hello"), "hello");
	ATF_CHECK_STREQ(ngettext("file", "files", 1), "Datei");
	ATF_CHECK_STREQ(ngettext("file", "files", 2), "Dateien");
	ATF_CHECK_STREQ(ngettext("file", "files", 0), "Dateien");
	ATF_CHECK_STREQ(dngettext(DOMAIN, "file", "files", 7), "Dateien");
	ATF_CHECK_STREQ(dcgettext(DOMAIN, "hello", LC_TIME), "Hallo Zeit");
	ATF_CHECK_STREQ(dcngettext(DOMAIN, "x", "xs", 2, LC_TIME), "xs");

	/* only LC_MESSAGES matters for gettext */
	ATF_REQUIRE(setlocale(LC_MESSAGES, "fr_FR.UTF-8") != NULL);
	ATF_CHECK_STREQ(gettext("hello"), "Bonjour");
	ATF_CHECK_STREQ(dcgettext(DOMAIN, "hello", LC_TIME), "Hallo Zeit");
	ATF_REQUIRE(setlocale(LC_MESSAGES, "C") != NULL);
	ATF_CHECK_STREQ(gettext("hello"), "hello");
}

ATF_TC(language_env);
ATF_TC_HEAD(language_env, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "LANGUAGE is searched before the locale name");
}
ATF_TC_BODY(language_env, tc)
{

	setup();
	if (setlocale(LC_ALL, "de_DE.UTF-8") == NULL)
		atf_tc_skip("locale de_DE.UTF-8 not installed");
	ATF_REQUIRE(setenv("LANGUAGE", "fr", 1) == 0);
	ATF_CHECK_STREQ(gettext("hello"), "Bonjour");
	ATF_REQUIRE(setenv("LANGUAGE", "zz:it", 1) == 0);
	ATF_CHECK_STREQ(gettext("hello"), "Hallo");
	ATF_REQUIRE(setenv("LANGUAGE", "", 1) == 0);
	ATF_CHECK_STREQ(gettext("hello"), "Hallo");
}

ATF_TC(l_forms);
ATF_TC_HEAD(l_forms, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "The *_l forms use the given locale, not the current one");
}
ATF_TC_BODY(l_forms, tc)
{
	locale_t lde, lfr;

	setup();
	lde = mklocale("de_DE.UTF-8");
	lfr = mklocale("fr_FR.UTF-8");
	ATF_CHECK_STREQ(gettext("hello"), "hello");
	ATF_CHECK_STREQ(gettext_l("hello", lde), "Hallo");
	ATF_CHECK_STREQ(gettext_l("hello", lfr), "Bonjour");
	ATF_CHECK_STREQ(dgettext_l(DOMAIN, "hello", lfr), "Bonjour");
	ATF_CHECK_STREQ(dcgettext_l(DOMAIN, "hello", LC_TIME, lde),
	    "Hallo Zeit");
	ATF_CHECK_STREQ(ngettext_l("file", "files", 1, lde), "Datei");
	ATF_CHECK_STREQ(ngettext_l("file", "files", 3, lde), "Dateien");
	ATF_CHECK_STREQ(ngettext_l("file", "files", 3, lfr), "files");
	ATF_CHECK_STREQ(dngettext_l(DOMAIN, "file", "files", 3, lde),
	    "Dateien");
	ATF_CHECK_STREQ(dcngettext_l(DOMAIN, "file", "files", 1,
	    LC_MESSAGES, lde), "Datei");
	ATF_CHECK_STREQ(gettext_l("hello", LC_C_LOCALE), "hello");
	ATF_CHECK_STREQ(gettext("hello"), "hello");

	/* uselocale changes what the plain forms see, in this thread */
	ATF_REQUIRE(uselocale(lfr) != (locale_t)0);
	ATF_CHECK_STREQ(gettext("hello"), "Bonjour");
	ATF_CHECK_STREQ(gettext_l("hello", lde), "Hallo");
	ATF_REQUIRE(uselocale(LC_GLOBAL_LOCALE) != (locale_t)0);
	ATF_CHECK_STREQ(gettext("hello"), "hello");
	freelocale(lde);
	freelocale(lfr);
}

ATF_TC(codeset);
ATF_TC_HEAD(codeset, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Translations are converted to the codeset of the locale in "
	    "use, or the one bound to the domain");
}
ATF_TC_BODY(codeset, tc)
{
	locale_t lu, l1;
	const char *a, *b;

	setup();
	/* replace de with an ISO 8859-1 catalog */
	write_mo("de", "LC_MESSAGES", "ISO-8859-1", de_latin1, 1, 0);
	lu = mklocale("de_DE.UTF-8");
	l1 = mklocale("de_DE.ISO8859-1");
	a = gettext_l("bye", lu);
	b = gettext_l("bye", l1);
	ATF_CHECK_STREQ(a, "Tsch\xc3\xbc\xc3\x9f");
	ATF_CHECK_STREQ(b, "Tsch\xfc\xdf");
	/* and again, from the conversion cache */
	ATF_CHECK_STREQ(gettext_l("bye", lu), "Tsch\xc3\xbc\xc3\x9f");
	ATF_CHECK_STREQ(gettext_l("bye", l1), "Tsch\xfc\xdf");

	ATF_REQUIRE_STREQ(bind_textdomain_codeset(DOMAIN, "UTF-8"), "UTF-8");
	ATF_CHECK_STREQ(gettext_l("bye", l1), "Tsch\xc3\xbc\xc3\x9f");
	ATF_CHECK_STREQ(bind_textdomain_codeset(DOMAIN, NULL), "UTF-8");
	freelocale(lu);
	freelocale(l1);
}

#define	NITER	20000

struct worker {
	locale_t loc;
	const char *hello;
	const char *many;
	int bad;
};

static void *
work(void *arg)
{
	struct worker *w = arg;
	const char *s;
	int i;

	ATF_REQUIRE(uselocale(w->loc) != (locale_t)0);
	for (i = 0; i < NITER; i++) {
		s = gettext("hello");
		if (s == NULL || strcmp(s, w->hello) != 0)
			w->bad++;
		s = ngettext("file", "files", 2);
		if (s == NULL || strcmp(s, w->many) != 0)
			w->bad++;
	}
	return NULL;
}

ATF_TC(threads);
ATF_TC_HEAD(threads, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Threads in different locales look up the same domain at once");
}
ATF_TC_BODY(threads, tc)
{
	struct worker w[4];
	pthread_t t[4];
	int i;

	setup();
	w[0].loc = w[2].loc = mklocale("de_DE.UTF-8");
	w[1].loc = w[3].loc = mklocale("fr_FR.UTF-8");
	for (i = 0; i < 4; i++) {
		w[i].hello = (i & 1) ? "Bonjour" : "Hallo";
		w[i].many = (i & 1) ? "files" : "Dateien";
		w[i].bad = 0;
		ATF_REQUIRE(pthread_create(&t[i], NULL, work, &w[i]) == 0);
	}
	for (i = 0; i < 4; i++) {
		ATF_REQUIRE(pthread_join(t[i], NULL) == 0);
		ATF_CHECK_EQ_MSG(w[i].bad, 0, "thread %d: %d wrong", i,
		    w[i].bad);
	}
}

ATF_TC(domains);
ATF_TC_HEAD(domains, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "textdomain and bindtextdomain");
}
ATF_TC_BODY(domains, tc)
{

	ATF_CHECK_STREQ(textdomain(NULL), "messages");
	ATF_CHECK_STREQ(textdomain("abc"), "abc");
	ATF_CHECK_STREQ(textdomain(NULL), "abc");
	ATF_CHECK_STREQ(textdomain(""), "messages");
	ATF_CHECK(bindtextdomain(NULL, "/x") == NULL);
	ATF_CHECK(bindtextdomain("", "/x") == NULL);
	/* trailing slashes are discarded */
	ATF_CHECK_STREQ(bindtextdomain("abc", "/some/dir//"), "/some/dir");
	ATF_CHECK_STREQ(bindtextdomain("abc", NULL), "/some/dir");
	ATF_CHECK_STREQ(bindtextdomain("abc", "/"), "/");
	ATF_CHECK(bind_textdomain_codeset("abc", NULL) == NULL);
}

ATF_TC(expr_macros);
ATF_TC_HEAD(expr_macros, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "the *pgettext_expr macros pass every argument through");
}
ATF_TC_BODY(expr_macros, tc)
{
	const char *one = "one", *many = "many";

	ATF_REQUIRE(setlocale(LC_ALL, "C") != NULL);
	ATF_CHECK_STREQ(pgettext_expr("ctx", one), "one");
	ATF_CHECK_STREQ(dpgettext_expr("d", "ctx", one), "one");
	ATF_CHECK_STREQ(dcpgettext_expr("d", "ctx", one, LC_MESSAGES), "one");
	ATF_CHECK_STREQ(npgettext_expr("ctx", one, many, 1), "one");
	ATF_CHECK_STREQ(npgettext_expr("ctx", one, many, 2), "many");
	/* this one used to name a parameter it did not declare */
	ATF_CHECK_STREQ(dnpgettext_expr("d", "ctx", one, many, 1), "one");
	ATF_CHECK_STREQ(dnpgettext_expr("d", "ctx", one, many, 2), "many");
	ATF_CHECK_STREQ(dcnpgettext_expr("d", "ctx", one, many, 2,
	    LC_MESSAGES), "many");
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, c_locale);
	ATF_TP_ADD_TC(tp, setlocale_selects);
	ATF_TP_ADD_TC(tp, language_env);
	ATF_TP_ADD_TC(tp, l_forms);
	ATF_TP_ADD_TC(tp, codeset);
	ATF_TP_ADD_TC(tp, threads);
	ATF_TP_ADD_TC(tp, domains);
	ATF_TP_ADD_TC(tp, expr_macros);

	return atf_no_error();
}
