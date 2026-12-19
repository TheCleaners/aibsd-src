/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The calls that set a process's user IDs (do_setresuid and its
 * callers sys_setuid, sys_seteuid, sys_setreuid and sys_setresuid in
 * sys/kern/kern_prot.c, copied here with the credential reduced to its
 * three IDs), against what POSIX.1-2024 says each call does, for any
 * three IDs a process may hold and any arguments.  The group ID calls
 * (do_setresgid, sys_setgid, sys_setegid, sys_setregid, sys_setresgid)
 * are the same text over the group IDs.
 *
 * Privilege is the traditional one, an effective user ID of 0
 * (secmodel_suser answering KAUTH_PROCESS_SETID).
 *
 * For each call: the error is the one POSIX gives; the real,
 * effective and saved IDs afterwards are the ones POSIX gives; a call
 * that fails changes nothing; a call that changes an ID marks the
 * process as having changed its IDs; and a process without privilege
 * never ends with an ID it did not hold before.
 *
 * Where POSIX leaves a choice the model takes the kernel's: setuid and
 * seteuid with an argument of -1 are not considered, and an
 * unprivileged setreuid may set the real ID to the effective or the
 * saved one.
 *
 * With -DNO_BARRIER setreuid sets the saved ID only when the real ID
 * changes its value, and the check fails.
 */

#include <assert.h>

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

struct cred {
	uid_t	r, e, s;
};

static struct cred p_cred;	/* the process's credential */
static struct cred o, w;	/* before the call, and what POSIX wants */
static int sugid;		/* PK_SUGID, set by proc_crmod_leave */

uid_t	nondet_uid(void);
int	nondet_int(void);

#define	kauth_cred_getuid(c)	((c)->r)
#define	kauth_cred_geteuid(c)	((c)->e)
#define	kauth_cred_getsvuid(c)	((c)->s)

static int
kauth_authorize_setid(const struct cred *c)
{

	return c->e == 0 ? 0 : EPERM;
}

static int
do_setresuid(uid_t r, uid_t e, uid_t sv, u_int flags)
{
	struct cred *cred = &p_cred, ncred;

	if ((r != -1
	    && !((flags & ID_R_EQ_R) && r == kauth_cred_getuid(cred))
	    && !((flags & ID_R_EQ_E) && r == kauth_cred_geteuid(cred))
	    && !((flags & ID_R_EQ_S) && r == kauth_cred_getsvuid(cred))) ||
	    (e != -1
	    && !((flags & ID_E_EQ_R) && e == kauth_cred_getuid(cred))
	    && !((flags & ID_E_EQ_E) && e == kauth_cred_geteuid(cred))
	    && !((flags & ID_E_EQ_S) && e == kauth_cred_getsvuid(cred))) ||
	    (sv != -1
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
	sugid = 1;
	return 0;
}

static int
sys_setuid(uid_t uid)
{
	int error;

	error = do_setresuid(uid, uid, uid, 0);
	if (error == EPERM)
		error = do_setresuid(-1, uid, -1, ID_E_EQ_R | ID_E_EQ_S);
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

int
main(void)
{
	uid_t a = nondet_uid(), b = nondet_uid(), c = nondet_uid();
	int call = nondet_int(), priv, err, werr = 0;

	o.r = nondet_uid();
	o.e = nondet_uid();
	o.s = nondet_uid();
	__CPROVER_assume(o.r != -1 && o.e != -1 && o.s != -1);
	p_cred = o;
	sugid = 0;
	priv = o.e == 0;
	w = o;

#define	HELD(x)	((x) == o.r || (x) == o.e || (x) == o.s)

	switch (call) {
	case 0:		/* setresuid */
		if (!priv && ((a != -1 && !HELD(a)) ||
		    (b != -1 && !HELD(b)) || (c != -1 && !HELD(c))))
			werr = EPERM;
		else {
			if (a != -1)
				w.r = a;
			if (b != -1)
				w.e = b;
			if (c != -1)
				w.s = c;
		}
		err = sys_setresuid(a, b, c);
		break;
	case 1:		/* setuid */
		__CPROVER_assume(a != -1);
		if (priv)
			w.r = w.e = w.s = a;
		else if (a == o.r || a == o.s)
			w.e = a;
		else
			werr = EPERM;
		err = sys_setuid(a);
		break;
	case 2:		/* seteuid */
		__CPROVER_assume(a != -1);
		if (priv || a == o.r || a == o.s)
			w.e = a;
		else
			werr = EPERM;
		err = sys_seteuid(a);
		break;
	case 3:		/* setreuid */
		if (!priv && ((b != -1 && !HELD(b)) ||
		    (a != -1 && !HELD(a))))
			werr = EPERM;
		else {
			if (a != -1)
				w.r = a;
			if (b != -1)
				w.e = b;
			if (a != -1 || (b != -1 && b != o.r))
				w.s = w.e;
		}
		err = sys_setreuid(a, b);
		break;
	default:
		return 0;
	}

	assert(err == werr);
	assert(p_cred.r == w.r && p_cred.e == w.e && p_cred.s == w.s);
	assert(err == 0 ||
	    (p_cred.r == o.r && p_cred.e == o.e && p_cred.s == o.s));
	assert((p_cred.r == o.r && p_cred.e == o.e && p_cred.s == o.s) ||
	    sugid);
	assert(priv ||
	    (HELD(p_cred.r) && HELD(p_cred.e) && HELD(p_cred.s)));
	return 0;
}
