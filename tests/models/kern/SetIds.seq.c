/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The calls that set a process's user and group IDs (do_setresuid
 * and its callers sys_setuid, sys_seteuid, sys_setreuid and
 * sys_setresuid; do_setresgid and sys_setgid, sys_setegid,
 * sys_setregid and sys_setresgid; all in sys/kern/kern_prot.c, copied
 * here with the credential reduced to its six IDs), against what
 * POSIX.1-2024 says each call does, for any IDs a process may hold and
 * any arguments.
 *
 * Privilege is the traditional one, an effective user ID of 0
 * (secmodel_suser answering KAUTH_PROCESS_SETID), for the group ID
 * calls too: an effective group ID of 0 gives nothing.
 *
 * For each call (properties named as in the assertions):
 *   error	the error is the one POSIX gives;
 *   ids	the real, effective and saved IDs afterwards are the ones
 *		POSIX gives, and the IDs of the other kind are untouched;
 *   atomic	a call that fails changes nothing;
 *   sugid	a call that changes an ID marks the process as having
 *		changed its IDs;
 *   held	a process without privilege never ends with an ID it did
 *		not hold before.
 *
 * Where POSIX leaves a choice the model takes the kernel's: setuid and
 * seteuid with an argument of -1 are not considered, and an
 * unprivileged setreuid may set the real ID to the effective or the
 * saved one.  The process and LWP credential are one here: the calls
 * read and replace the process's, and the LWPs pick it up later.
 *
 * Each property has a variant that breaks it, and run-models wants it
 * to fail there:
 * Variant NO_BARRIER breaks: ids
 *	setreuid and setregid set the saved ID only when the real ID
 *	changes its value (the rule before POSIX.1-2008 was followed).
 * Variant NO_FALLBACK breaks: error
 *	setuid and setgid without privilege fail instead of setting the
 *	effective ID to the real or saved one.
 * Variant NO_EARLY_CHECK breaks: atomic
 *	the new real ID is stored before privilege is asked for.
 * Variant NO_SUGID breaks: sugid
 *	a change does not mark the process.
 * Variant NO_SAVED_CHECK breaks: held
 *	a new saved ID is not checked against the IDs held.
 */

typedef unsigned int uid_t;
typedef unsigned int u_int;

#define	EPERM		1

#define	ID_R_EQ_R	0x001
#define	ID_R_EQ_E	0x002
#define	ID_R_EQ_S	0x004
#define	ID_E_EQ_R	0x010
#define	ID_E_EQ_E	0x020
#define	ID_E_EQ_S	0x040
#define	ID_S_EQ_R	0x100
#define	ID_S_EQ_E	0x200
#define	ID_S_EQ_S	0x400

typedef unsigned int gid_t;

struct cred {
	uid_t	r, e, s;	/* user IDs */
	gid_t	gr, ge, gs;	/* group IDs */
};

static struct cred p_cred;	/* the process's credential */
static struct cred o, w;	/* before the call, and what POSIX wants */
static int sugid;		/* PK_SUGID, set by proc_crmod_leave */

uid_t	nondet_uid(void);
int	nondet_int(void);

#define	kauth_cred_getuid(c)	((c)->r)
#define	kauth_cred_geteuid(c)	((c)->e)
#define	kauth_cred_getsvuid(c)	((c)->s)
#define	kauth_cred_getgid(c)	((c)->gr)
#define	kauth_cred_getegid(c)	((c)->ge)
#define	kauth_cred_getsvgid(c)	((c)->gs)

static int
kauth_authorize_setid(const struct cred *c)
{

	return c->e == 0 ? 0 : EPERM;
}

static int
do_setresuid(uid_t r, uid_t e, uid_t sv, u_int flags)
{
	struct cred *cred = &p_cred, ncred;

#ifdef NO_EARLY_CHECK
	if (r != -1)
		cred->r = r;
#endif
	if ((r != -1
	    && !((flags & ID_R_EQ_R) && r == kauth_cred_getuid(cred))
	    && !((flags & ID_R_EQ_E) && r == kauth_cred_geteuid(cred))
	    && !((flags & ID_R_EQ_S) && r == kauth_cred_getsvuid(cred))) ||
	    (e != -1
	    && !((flags & ID_E_EQ_R) && e == kauth_cred_getuid(cred))
	    && !((flags & ID_E_EQ_E) && e == kauth_cred_geteuid(cred))
	    && !((flags & ID_E_EQ_S) && e == kauth_cred_getsvuid(cred))) ||
	    (sv != -1
#ifdef NO_SAVED_CHECK
	    && 0
#endif
	    && !((flags & ID_S_EQ_R) && sv == kauth_cred_getuid(cred))
	    && !((flags & ID_S_EQ_E) && sv == kauth_cred_geteuid(cred))
	    && !((flags & ID_S_EQ_S) && sv == kauth_cred_getsvuid(cred)))) {
		int error;

		error = kauth_authorize_setid(cred);
		if (error != 0)
			return error;
	}

	/* If nothing has changed, short circuit the request */
	if ((r == -1 || r == kauth_cred_getuid(cred))
	    && (e == -1 || e == kauth_cred_geteuid(cred))
	    && (sv == -1 || sv == kauth_cred_getsvuid(cred)))
		return 0;

	ncred = *cred;
	if (r != -1 && r != ncred.r)
		ncred.r = r;
	if (sv != -1)
		ncred.s = sv;
	if (e != -1)
		ncred.e = e;

	/* proc_crmod_leave(ncred, cred, true) */
	p_cred = ncred;
#ifndef NO_SUGID
	sugid = 1;
#endif
	return 0;
}

static int
do_setresgid(gid_t r, gid_t e, gid_t sv, u_int flags)
{
	struct cred *cred = &p_cred, ncred;

#ifdef NO_EARLY_CHECK
	if (r != -1)
		cred->gr = r;
#endif
	if ((r != -1
	    && !((flags & ID_R_EQ_R) && r == kauth_cred_getgid(cred))
	    && !((flags & ID_R_EQ_E) && r == kauth_cred_getegid(cred))
	    && !((flags & ID_R_EQ_S) && r == kauth_cred_getsvgid(cred))) ||
	    (e != -1
	    && !((flags & ID_E_EQ_R) && e == kauth_cred_getgid(cred))
	    && !((flags & ID_E_EQ_E) && e == kauth_cred_getegid(cred))
	    && !((flags & ID_E_EQ_S) && e == kauth_cred_getsvgid(cred))) ||
	    (sv != -1
#ifdef NO_SAVED_CHECK
	    && 0
#endif
	    && !((flags & ID_S_EQ_R) && sv == kauth_cred_getgid(cred))
	    && !((flags & ID_S_EQ_E) && sv == kauth_cred_getegid(cred))
	    && !((flags & ID_S_EQ_S) && sv == kauth_cred_getsvgid(cred)))) {
		int error;

		error = kauth_authorize_setid(cred);
		if (error != 0)
			return error;
	}

	/* If nothing has changed, short circuit the request */
	if ((r == -1 || r == kauth_cred_getgid(cred))
	    && (e == -1 || e == kauth_cred_getegid(cred))
	    && (sv == -1 || sv == kauth_cred_getsvgid(cred)))
		return 0;

	ncred = *cred;
	if (r != -1)
		ncred.gr = r;
	if (sv != -1)
		ncred.gs = sv;
	if (e != -1)
		ncred.ge = e;

	/* proc_crmod_leave(ncred, cred, true) */
	p_cred = ncred;
#ifndef NO_SUGID
	sugid = 1;
#endif
	return 0;
}

static int
sys_setuid(uid_t uid)
{
	int error;

	error = do_setresuid(uid, uid, uid, 0);
#ifndef NO_FALLBACK
	if (error == EPERM)
		error = do_setresuid(-1, uid, -1, ID_E_EQ_R | ID_E_EQ_S);
#endif
	return error;
}

static int
sys_seteuid(uid_t euid)
{

	return do_setresuid(-1, euid, -1, ID_E_EQ_R | ID_E_EQ_S);
}

static int
sys_setreuid(uid_t ruid, uid_t euid)
{
	struct cred *cred = &p_cred;
	uid_t svuid;

#ifndef NO_BARRIER
	if (ruid != -1 || (euid != -1 && euid != kauth_cred_getuid(cred)))
		svuid = euid == -1 ? kauth_cred_geteuid(cred) : euid;
	else
		svuid = -1;
	if (ruid == -1)
		ruid = kauth_cred_getuid(cred);
	if (euid == -1)
		euid = kauth_cred_geteuid(cred);
#else
	if (ruid == -1)
		ruid = kauth_cred_getuid(cred);
	if (euid == -1)
		euid = kauth_cred_geteuid(cred);
	svuid = (ruid == kauth_cred_getuid(cred)) ? -1 : euid;
#endif

	return do_setresuid(ruid, euid, svuid,
			    ID_R_EQ_R | ID_R_EQ_E | ID_R_EQ_S |
			    ID_E_EQ_R | ID_E_EQ_E | ID_E_EQ_S |
			    ID_S_EQ_R | ID_S_EQ_E | ID_S_EQ_S);
}

static int
sys_setresuid(uid_t ruid, uid_t euid, uid_t suid)
{

	return do_setresuid(ruid, euid, suid,
	    ID_R_EQ_R | ID_R_EQ_E | ID_R_EQ_S |
	    ID_E_EQ_R | ID_E_EQ_E | ID_E_EQ_S |
	    ID_S_EQ_R | ID_S_EQ_E | ID_S_EQ_S);
}

static int
sys_setgid(gid_t gid)
{
	int error;

	error = do_setresgid(gid, gid, gid, 0);
#ifndef NO_FALLBACK
	if (error == EPERM)
		error = do_setresgid(-1, gid, -1, ID_E_EQ_R | ID_E_EQ_S);
#endif
	return error;
}

static int
sys_setegid(gid_t egid)
{

	return do_setresgid(-1, egid, -1, ID_E_EQ_R | ID_E_EQ_S);
}

static int
sys_setregid(gid_t rgid, gid_t egid)
{
	struct cred *cred = &p_cred;
	gid_t svgid;

#ifndef NO_BARRIER
	if (rgid != -1 || (egid != -1 && egid != kauth_cred_getgid(cred)))
		svgid = egid == -1 ? kauth_cred_getegid(cred) : egid;
	else
		svgid = -1;
	if (rgid == -1)
		rgid = kauth_cred_getgid(cred);
	if (egid == -1)
		egid = kauth_cred_getegid(cred);
#else
	if (rgid == -1)
		rgid = kauth_cred_getgid(cred);
	if (egid == -1)
		egid = kauth_cred_getegid(cred);
	svgid = (rgid == kauth_cred_getgid(cred)) ? -1 : egid;
#endif

	return do_setresgid(rgid, egid, svgid,
			ID_R_EQ_R | ID_R_EQ_E | ID_R_EQ_S |
			ID_E_EQ_R | ID_E_EQ_E | ID_E_EQ_S |
			ID_S_EQ_R | ID_S_EQ_E | ID_S_EQ_S);
}

static int
sys_setresgid(gid_t rgid, gid_t egid, gid_t sgid)
{

	return do_setresgid(rgid, egid, sgid,
	    ID_R_EQ_R | ID_R_EQ_E | ID_R_EQ_S |
	    ID_E_EQ_R | ID_E_EQ_E | ID_E_EQ_S |
	    ID_S_EQ_R | ID_S_EQ_E | ID_S_EQ_S);
}

/*
 * What POSIX wants from one call of kind g (0: user IDs, 1: group IDs)
 * on the IDs before, o, with privilege priv: w holds the IDs, the
 * result is the error.
 */
static int
want(int call, int g, uid_t a, uid_t b, uid_t c, int priv)
{
	uid_t or_ = g ? o.gr : o.r, oe = g ? o.ge : o.e, os = g ? o.gs : o.s;
	uid_t wr = or_, we = oe, ws = os;
	int werr = 0;

#define	HELD(x)	((x) == or_ || (x) == oe || (x) == os)

	switch (call) {
	case 0:		/* setresuid, setresgid */
		if (!priv && ((a != -1 && !HELD(a)) ||
		    (b != -1 && !HELD(b)) || (c != -1 && !HELD(c))))
			werr = EPERM;
		else {
			if (a != -1)
				wr = a;
			if (b != -1)
				we = b;
			if (c != -1)
				ws = c;
		}
		break;
	case 1:		/* setuid, setgid */
		if (priv)
			wr = we = ws = a;
		else if (a == or_ || a == os)
			we = a;
		else
			werr = EPERM;
		break;
	case 2:		/* seteuid, setegid */
		if (priv || a == or_ || a == os)
			we = a;
		else
			werr = EPERM;
		break;
	case 3:		/* setreuid, setregid */
		if (!priv && ((b != -1 && !HELD(b)) ||
		    (a != -1 && !HELD(a))))
			werr = EPERM;
		else {
			if (a != -1)
				wr = a;
			if (b != -1)
				we = b;
			if (a != -1 || (b != -1 && b != or_))
				ws = we;
		}
		break;
	}
#undef	HELD
	if (g) {
		w.gr = wr;
		w.ge = we;
		w.gs = ws;
	} else {
		w.r = wr;
		w.e = we;
		w.s = ws;
	}
	return werr;
}

static int
docall(int call, int g, uid_t a, uid_t b, uid_t c)
{

	switch (call) {
	case 0:
		return g ? sys_setresgid(a, b, c) : sys_setresuid(a, b, c);
	case 1:
		return g ? sys_setgid(a) : sys_setuid(a);
	case 2:
		return g ? sys_setegid(a) : sys_seteuid(a);
	default:
		return g ? sys_setregid(a, b) : sys_setreuid(a, b);
	}
}

#define	SAME(x, y)	((x).r == (y).r && (x).e == (y).e && (x).s == (y).s && \
			 (x).gr == (y).gr && (x).ge == (y).ge && (x).gs == (y).gs)
#define	HELDU(x)	((x) == o.r || (x) == o.e || (x) == o.s)
#define	HELDG(x)	((x) == o.gr || (x) == o.ge || (x) == o.gs)

int
main(void)
{
	uid_t a = nondet_uid(), b = nondet_uid(), c = nondet_uid();
	int call = nondet_int(), g = nondet_int() & 1, priv, err, werr;

	o.r = nondet_uid();
	o.e = nondet_uid();
	o.s = nondet_uid();
	o.gr = nondet_uid();
	o.ge = nondet_uid();
	o.gs = nondet_uid();
	__CPROVER_assume(o.r != -1 && o.e != -1 && o.s != -1);
	__CPROVER_assume(o.gr != -1 && o.ge != -1 && o.gs != -1);
	p_cred = o;
	sugid = 0;
	priv = o.e == 0;
	w = o;

	__CPROVER_assume(call >= 0 && call <= 3);
	if (call == 1 || call == 2)
		__CPROVER_assume(a != -1);

	werr = want(call, g, a, b, c, priv);
	err = docall(call, g, a, b, c);

	__CPROVER_assert(err == werr, "error");
	__CPROVER_assert(SAME(p_cred, w), "ids");
	__CPROVER_assert(err == 0 || SAME(p_cred, o), "atomic");
	__CPROVER_assert(SAME(p_cred, o) || sugid, "sugid");
	__CPROVER_assert(priv ||
	    (HELDU(p_cred.r) && HELDU(p_cred.e) && HELDU(p_cred.s) &&
	    HELDG(p_cred.gr) && HELDG(p_cred.ge) && HELDG(p_cred.gs)),
	    "held");
	return 0;
}
