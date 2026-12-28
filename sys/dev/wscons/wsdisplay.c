/* $NetBSD: wsdisplay.c,v 1.169 2026/11/10 03:05:01 thorpej Exp $ */

/*
 * Copyright (c) 1996, 1997 Christopher G. Demetriou.  All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. All advertising materials mentioning features or use of this software
 *    must display the following acknowledgement:
 *      This product includes software developed by Christopher G. Demetriou
 *	for the NetBSD Project.
 * 4. The name of the author may not be used to endorse or promote products
 *    derived from this software without specific prior written permission
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: wsdisplay.c,v 1.169 2026/11/10 03:05:01 thorpej Exp $");

#ifdef _KERNEL_OPT
#include "opt_wsdisplay_compat.h"
#include "opt_wsmsgattrs.h"
#endif

#include "wskbd.h"
#include "wsmux.h"
#include "wsdisplay.h"

#include <sys/param.h>
#include <sys/conf.h>
#include <sys/device.h>
#include <sys/ioctl.h>
#include <sys/poll.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/proc.h>
#include <sys/malloc.h>
#include <sys/syslog.h>
#include <sys/systm.h>
#include <sys/tty.h>
#include <sys/signalvar.h>
#include <sys/errno.h>
#include <sys/fcntl.h>
#include <sys/vnode.h>
#include <sys/kauth.h>
#include <sys/sysctl.h>
#include <sys/atomic.h>

#include <dev/wscons/wsconsio.h>
#include <dev/wscons/wseventvar.h>
#include <dev/wscons/wsmuxvar.h>
#include <dev/wscons/wsdisplayvar.h>
#include <dev/wscons/wsksymvar.h>
#include <dev/wscons/wsksymdef.h>
#include <dev/wscons/wsemulvar.h>
#include <dev/wscons/wscons_callbacks.h>
#include <dev/cons.h>

#include "locators.h"
#include "ioconf.h"

#ifdef WSDISPLAY_MULTICONS
static bool wsdisplay_multicons_enable = true;
static bool wsdisplay_multicons_suspended = false;
#endif

/* Console device before replaced by wsdisplay */
static struct consdev *wsdisplay_ocn;

struct wsscreen_internal {
	const struct wsdisplay_emulops *emulops;
	void	*emulcookie;

	const struct wsscreen_descr *scrdata;

	const struct wsemul_ops *wsemul;
	void	*wsemulcookie;
};

struct wsscreen {
	struct wsscreen_internal *scr_dconf;

	struct tty *scr_tty;
	int	scr_hold_screen;		/* hold tty output */

	int scr_flags;
#define SCR_OPEN 1		/* is it open? */
#define SCR_WAITACTIVE 2	/* someone waiting on activation */
#define SCR_GRAPHICS 4		/* graphics mode, no text (emulation) output */
#define	SCR_DUMBFB 8		/* in use as a dumb fb (iff SCR_GRAPHICS) */
	const struct wscons_syncops *scr_syncops;
	void *scr_synccookie;

#ifdef WSDISPLAY_COMPAT_RAWKBD
	int scr_rawkbd;
#endif

#ifdef WSDISPLAY_MULTICONS
	callout_t scr_getc_ch;
#endif

	struct wsdisplay_softc *sc;

	/* XXX this is to support a hack in emulinput, see comment below */
	int scr_in_ttyoutput;
};

static struct wsscreen *wsscreen_attach(struct wsdisplay_softc *, int,
				 const char *,
				 const struct wsscreen_descr *, void *,
				 int, int, long);
static void wsscreen_detach(struct wsscreen *);
static int wsdisplay_addscreen(struct wsdisplay_softc *, int, const char *, const char *);
static void wsdisplay_addscreen_print(struct wsdisplay_softc *, int, int);
static void wsdisplay_closescreen(struct wsdisplay_softc *, struct wsscreen *);
static int wsdisplay_delscreen(struct wsdisplay_softc *, int, int);

#define WSDISPLAY_MAXSCREEN 8

struct wsdisplay_softc {
	device_t sc_dev;

	const struct wsdisplay_accessops *sc_accessops;
	void	*sc_accesscookie;

	const struct wsscreen_list *sc_scrdata;
#ifdef WSDISPLAY_SCROLLSUPPORT
	struct wsdisplay_scroll_data sc_scroll_values;
#endif

	struct wsscreen *sc_scr[WSDISPLAY_MAXSCREEN];
	int sc_focusidx;	/* available only if sc_focus isn't null */
	struct wsscreen *sc_focus;

	struct wseventvar evar;		/* of the status node */
	bool	sc_dying;

	int	sc_isconsole;

	int sc_flags;
#define SC_SWITCHPENDING 1
#define SC_SWITCHERROR 2
#define SC_XATTACHED 4 /* X server active */
	kmutex_t sc_flagsmtx; /* for flags, might also be used for focus */
	kcondvar_t sc_flagscv;

	int sc_screenwanted, sc_oldscreen; /* valid with SC_SWITCHPENDING */

#if NWSKBD > 0
	struct wsevsrc *sc_input;
#ifdef WSDISPLAY_COMPAT_RAWKBD
	int sc_rawkbd;
#endif
#endif /* NWSKBD > 0 */
};

#ifdef WSDISPLAY_SCROLLSUPPORT

struct wsdisplay_scroll_data wsdisplay_default_scroll_values = {
	WSDISPLAY_SCROLL_DOALL,
	25,
	2,
};
#endif

/* Autoconfiguration definitions. */
static int wsdisplay_emul_match(device_t , cfdata_t, void *);
static void wsdisplay_emul_attach(device_t, device_t, void *);
static int wsdisplay_emul_detach(device_t, int);
static int wsdisplay_noemul_match(device_t, cfdata_t, void *);
static void wsdisplay_noemul_attach(device_t, device_t, void *);
static bool wsdisplay_suspend(device_t, const pmf_qual_t *);

CFATTACH_DECL_NEW(wsdisplay_emul, sizeof (struct wsdisplay_softc),
    wsdisplay_emul_match, wsdisplay_emul_attach, wsdisplay_emul_detach, NULL);
  
CFATTACH_DECL_NEW(wsdisplay_noemul, sizeof (struct wsdisplay_softc),
    wsdisplay_noemul_match, wsdisplay_noemul_attach, NULL, NULL);

dev_type_open(wsdisplayopen);
dev_type_close(wsdisplayclose);
dev_type_read(wsdisplayread);
dev_type_write(wsdisplaywrite);
dev_type_ioctl(wsdisplayioctl);
dev_type_stop(wsdisplaystop);
dev_type_tty(wsdisplaytty);
dev_type_poll(wsdisplaypoll);
dev_type_mmap(wsdisplaymmap);
dev_type_kqfilter(wsdisplaykqfilter);

const struct cdevsw wsdisplay_cdevsw = {
	.d_open = wsdisplayopen,
	.d_close = wsdisplayclose,
	.d_read = wsdisplayread,
	.d_write = wsdisplaywrite,
	.d_ioctl = wsdisplayioctl,
	.d_stop = wsdisplaystop,
	.d_tty = wsdisplaytty,
	.d_poll = wsdisplaypoll,
	.d_mmap = wsdisplaymmap,
	.d_kqfilter = wsdisplaykqfilter,
	.d_discard = nodiscard,
	.d_flag = D_TTY
};

static void wsdisplaystart(struct tty *);
static int wsdisplayparam(struct tty *, struct termios *);


#define	WSDISPLAYUNIT(dev)	(minor(dev) >> 8)
#define	WSDISPLAYSCREEN(dev)	(minor(dev) & 0xff)
#define	WSDISPLAYSTATSCREEN	254
#define	WSDISPLAYCTLSCREEN	255
#define ISWSDISPLAYSTAT(dev)	(WSDISPLAYSCREEN(dev) == WSDISPLAYSTATSCREEN)
#define ISWSDISPLAYCTL(dev)	(WSDISPLAYSCREEN(dev) == WSDISPLAYCTLSCREEN)
#define WSDISPLAYMINOR(unit, screen)	(((unit) << 8) | (screen))

#define	WSSCREEN_HAS_EMULATOR(scr)	((scr)->scr_dconf->wsemul != NULL)
#define	WSSCREEN_HAS_TTY(scr)	((scr)->scr_tty != NULL)

static void wsdisplay_common_attach(struct wsdisplay_softc *sc,
	    int console, int kbdmux, const struct wsscreen_list *,
	    const struct wsdisplay_accessops *accessops,
	    void *accesscookie);

#ifdef WSDISPLAY_COMPAT_RAWKBD
int wsdisplay_update_rawkbd(struct wsdisplay_softc *,
				 struct wsscreen *);
#endif

static int wsdisplay_console_initted;
static int wsdisplay_console_attached;
static struct wsdisplay_softc *wsdisplay_console_device;
static struct wsscreen_internal wsdisplay_console_conf;

/*
 * The terminals of a console display that went away -- a GPU driver
 * taking the console over from the firmware framebuffer, or unloading --
 * wait here, with the sessions on them, for the next console display:
 * it takes them over under the same unit, so /dev/ttyE* and the open
 * files on them stay valid.  Meanwhile reads, writes and tty ioctls go
 * on.  There may never be a new display, so nobody waits for one: output
 * counts as written, and its last part is kept for the new display to
 * draw.
 */
#define WSDISPLAY_EMULNAMELEN	16
#define WSDISPLAY_PARKED_TEXT	4096	/* a screen, more or less */
static struct {
	int	unit;			/* -1: nothing parked */
	struct tty *tty[WSDISPLAY_MAXSCREEN];
	char	emul[WSDISPLAY_MAXSCREEN][WSDISPLAY_EMULNAMELEN];
	u_char	*text[WSDISPLAY_MAXSCREEN];
	size_t	textlen[WSDISPLAY_MAXSCREEN];
	int	focusidx;
} wsdisplay_parked = { .unit = -1 };

static struct tty *wsdisplay_parked_tty(dev_t);
static void wsdisplay_parked_output(int, struct tty *);
static bool wsdisplay_park(struct wsdisplay_softc *);
static void wsdisplay_adopt(struct wsdisplay_softc *);
static void wsdisplay_unpark_all(void);
static void wsdisplay_hangup_tty(int);
static int wsdisplay_tty_open(struct tty *, dev_t, int, struct lwp *);

/*
 * While the console screen's tty is parked, /dev/console must still
 * name it (getty and login on constty go through cn_tab->cn_dev), and
 * the kernel's messages go to the console there was before the display
 * (serial, or nowhere).
 */
static int	wsdisplay_park_getc(dev_t);
static void	wsdisplay_park_putc(dev_t, int);
static void	wsdisplay_park_pollc(dev_t, int);
static struct consdev wsdisplay_parkcons = {
	.cn_getc = wsdisplay_park_getc,
	.cn_putc = wsdisplay_park_putc,
	.cn_pollc = wsdisplay_park_pollc,
	.cn_dev = NODEV,
	.cn_pri = CN_NORMAL,
};

static int wsdisplay_getc(dev_t);
static void wsdisplay_pollc(dev_t, int);

static int wsdisplay_cons_pollmode;
static int (*wsdisplay_cons_kbd_getc)(dev_t);
static void (*wsdisplay_cons_kbd_pollc)(dev_t, int);

static struct consdev wsdisplay_cons = {
	.cn_getc = wsdisplay_getc,
	.cn_putc = wsdisplay_cnputc,
	.cn_pollc = wsdisplay_pollc,
	.cn_dev = NODEV,
	.cn_pri = CN_NORMAL
};

#ifndef WSDISPLAY_DEFAULTSCREENS
# define WSDISPLAY_DEFAULTSCREENS	0
#endif
int wsdisplay_defaultscreens = WSDISPLAY_DEFAULTSCREENS;

static int wsdisplay_switch1(device_t, int, int);
static void wsdisplay_screen_resized(struct wsscreen *);
static void wsdisplay_switch1_cb(void *, int, int);
static int wsdisplay_switch2(device_t, int, int);
static void wsdisplay_switch2_cb(void *, int, int);
static int wsdisplay_switch3(device_t, int, int);
static void wsdisplay_switch3_cb(void *, int, int);

static void wsdisplay_swdone_cb(void *, int, int);
static int wsdisplay_dosync(struct wsdisplay_softc *, int);

int wsdisplay_clearonclose;

#ifdef WSDISPLAY_MULTICONS
/*
 * Replace cn_isconsole() so that we can enter DDB from old console.
 */
static bool
wsdisplay_cn_isconsole(dev_t dev)
{

	return (cn_tab == &wsdisplay_cons &&
		!wsdisplay_multicons_suspended &&
		wsdisplay_multicons_enable &&
		wsdisplay_ocn != NULL &&
		wsdisplay_ocn->cn_dev == dev);
}

/* The console this display mirrors: kern.consdevs (see cons.c). */
static struct consdev *
wsdisplay_cn_mirror(void)
{

	if (cn_tab == &wsdisplay_cons && !wsdisplay_multicons_suspended &&
	    wsdisplay_multicons_enable)
		return wsdisplay_ocn;
	return NULL;
}

static void
wsscreen_getc_poll(void *priv)
{
	struct wsscreen *scr = priv;
	int c;

	if (wsdisplay_multicons_enable &&
	    wsdisplay_ocn && wsdisplay_ocn->cn_getc &&
	    WSSCREEN_HAS_EMULATOR(scr) && WSSCREEN_HAS_TTY(scr)) {
		struct tty *tp = scr->scr_tty;
		do {
			c = wsdisplay_ocn->cn_getc(wsdisplay_ocn->cn_dev);
			if (c >= 0)
				(*tp->t_linesw->l_rint)((unsigned char)c, tp);
		} while (c >= 0);
	}

	callout_schedule(&scr->scr_getc_ch, mstohz(10));
}
#endif

static struct wsscreen *
wsscreen_attach(struct wsdisplay_softc *sc, int console, const char *emul,
	const struct wsscreen_descr *type, void *cookie, int ccol,
	int crow, long defattr)
{
	struct wsscreen_internal *dconf;
	struct wsscreen *scr;

	scr = malloc(sizeof(struct wsscreen), M_DEVBUF, M_WAITOK);

	if (console) {
		dconf = &wsdisplay_console_conf;
		/*
		 * If there's an emulation, tell it about the callback argument.
		 * The other stuff is already there.
		 */
		if (dconf->wsemul != NULL)
			(*dconf->wsemul->attach)(1, 0, 0, 0, 0, scr, 0);
	} else { /* not console */
		dconf = malloc(sizeof(struct wsscreen_internal),
			       M_DEVBUF, M_WAITOK);
		dconf->emulops = type->textops;
		dconf->emulcookie = cookie;
		if (dconf->emulops) {
			dconf->wsemul = wsemul_pick(emul);
			if (dconf->wsemul == NULL) {
				free(dconf, M_DEVBUF);
				free(scr, M_DEVBUF);
				return NULL;
			}
			dconf->wsemulcookie =
			  (*dconf->wsemul->attach)(0, type, cookie,
						   ccol, crow, scr, defattr);
		} else
			dconf->wsemul = NULL;
		dconf->scrdata = type;
	}

	scr->scr_dconf = dconf;

	scr->scr_tty = tty_alloc();
	tty_attach(scr->scr_tty);
	scr->scr_hold_screen = 0;
	if (WSSCREEN_HAS_EMULATOR(scr))
		scr->scr_flags = 0;
	else
		scr->scr_flags = SCR_GRAPHICS;

	scr->scr_syncops = 0;
	scr->sc = sc;
#ifdef WSDISPLAY_COMPAT_RAWKBD
	scr->scr_rawkbd = 0;
#endif
#ifdef WSDISPLAY_MULTICONS
	callout_init(&scr->scr_getc_ch, 0);
	callout_setfunc(&scr->scr_getc_ch, wsscreen_getc_poll, scr);
	if (console)
		callout_schedule(&scr->scr_getc_ch, mstohz(10));
#endif
	return scr;
}

static void
wsscreen_detach(struct wsscreen *scr)
{
	u_int ccol, crow; /* XXX */

	if (WSSCREEN_HAS_TTY(scr)) {
		tty_detach(scr->scr_tty);
		tty_free(scr->scr_tty);
	}
	if (WSSCREEN_HAS_EMULATOR(scr)) {
		(*scr->scr_dconf->wsemul->detach)(scr->scr_dconf->wsemulcookie,
						  &ccol, &crow);
		wsemul_drop(scr->scr_dconf->wsemul);
	}
	if (scr->scr_dconf->scrdata->capabilities & WSSCREEN_FREE)
		free(__UNCONST(scr->scr_dconf->scrdata), M_DEVBUF);
#ifdef WSDISPLAY_MULTICONS
	callout_halt(&scr->scr_getc_ch, NULL);
	callout_destroy(&scr->scr_getc_ch);
#endif
	if (scr->scr_dconf != &wsdisplay_console_conf)	/* static */
		free(scr->scr_dconf, M_DEVBUF);
	free(scr, M_DEVBUF);
}

const struct wsscreen_descr *
wsdisplay_screentype_pick(const struct wsscreen_list *scrdata, const char *name)
{
	int i;
	const struct wsscreen_descr *scr;

	KASSERT(scrdata->nscreens > 0);
	if (name == NULL)
		return scrdata->screens[0];

	for (i = 0; i < scrdata->nscreens; i++) {
		scr = scrdata->screens[i];
		if (!strcmp(name, scr->name))
			return scr;
	}

	return 0;
}

/*
 * print info about attached screen
 */
static void
wsdisplay_addscreen_print(struct wsdisplay_softc *sc, int idx, int count)
{
	aprint_verbose_dev(sc->sc_dev, "screen %d", idx);
	if (count > 1)
		aprint_verbose("-%d", idx + (count-1));
	aprint_verbose(" added (%s", sc->sc_scr[idx]->scr_dconf->scrdata->name);
	if (WSSCREEN_HAS_EMULATOR(sc->sc_scr[idx])) {
		aprint_verbose(", %s emulation",
			sc->sc_scr[idx]->scr_dconf->wsemul->name);
	}
	aprint_verbose(")\n");
}

static int
wsdisplay_addscreen(struct wsdisplay_softc *sc, int idx,
	const char *screentype, const char *emul)
{
	const struct wsscreen_descr *scrdesc;
	struct wsscreen_descr *scrdescr2;
	int error;
	void *cookie;
	int ccol, crow;
	long defattr;
	struct wsscreen *scr;
	int s;

	if (idx < 0 || idx >= WSDISPLAY_MAXSCREEN)
		return EINVAL;
	if (sc->sc_scr[idx] != NULL)
		return EBUSY;
	scrdesc = wsdisplay_screentype_pick(sc->sc_scrdata, screentype);
	if (!scrdesc)
		return ENXIO;

	/*
	 * if this screen can resize we need to copy the descr so each screen
	 * gets its own
	 */
	if (scrdesc->capabilities & WSSCREEN_RESIZE) {
		/* we want per screen wsscreen_descr */
		scrdescr2 = malloc(sizeof(struct wsscreen_descr), M_DEVBUF, M_WAITOK);
		memcpy(scrdescr2, scrdesc, sizeof(struct wsscreen_descr));
		scrdescr2->capabilities |= WSSCREEN_FREE;
		scrdesc = scrdescr2;
	}

	error = (*sc->sc_accessops->alloc_screen)(sc->sc_accesscookie,
			scrdesc, &cookie, &ccol, &crow, &defattr);
	if (error)
		return error;

	scr = wsscreen_attach(sc, 0, emul, scrdesc,
			      cookie, ccol, crow, defattr);
	if (scr == NULL) {
		(*sc->sc_accessops->free_screen)(sc->sc_accesscookie,
						 cookie);
		return ENXIO;
	}

	sc->sc_scr[idx] = scr;

	/* if no screen has focus yet, activate the first we get */
	s = spltty();
	if (!sc->sc_focus) {
		(*sc->sc_accessops->show_screen)(sc->sc_accesscookie,
						 scr->scr_dconf->emulcookie,
						 0, 0, 0);
		sc->sc_focusidx = idx;
		sc->sc_focus = scr;
	}
	splx(s);
	return 0;
}

static void
wsdisplay_closescreen(struct wsdisplay_softc *sc, struct wsscreen *scr)
{
	int maj, mn, idx;

	/* Its tty was parked (wsdisplay_park): no hangup, no revoke.  */
	if (!WSSCREEN_HAS_TTY(scr))
		return;

	/* hangup */
	if (WSSCREEN_HAS_TTY(scr)) {
		struct tty *tp = scr->scr_tty;
		(*tp->t_linesw->l_modem)(tp, 0);
	}

	/* locate the major number */
	maj = cdevsw_lookup_major(&wsdisplay_cdevsw);
	/* locate the screen index */
	for (idx = 0; idx < WSDISPLAY_MAXSCREEN; idx++)
		if (scr == sc->sc_scr[idx])
			break;
#ifdef DIAGNOSTIC
	if (idx == WSDISPLAY_MAXSCREEN)
		panic("wsdisplay_forceclose: bad screen");
#endif

	/* nuke the vnodes */
	mn = WSDISPLAYMINOR(device_unit(sc->sc_dev), idx);
	vdevgone(maj, mn, mn, VCHR);
}

#ifdef WSDISPLAY_SCROLLSUPPORT
void
wsdisplay_scroll(void *arg, int op)
{
	device_t dv = arg;
	struct wsdisplay_softc *sc = device_private(dv);
	struct wsscreen *scr;
	int lines;

	scr = sc->sc_focus;

	if (!scr)
		return;

	if (op == WSDISPLAY_SCROLL_RESET)
		lines = 0;
	else {
		lines = (op & WSDISPLAY_SCROLL_LOW) ?
			sc->sc_scroll_values.slowlines :
			sc->sc_scroll_values.fastlines;
		if (op & WSDISPLAY_SCROLL_BACKWARD)
			lines = -(lines);
	}

	if (sc->sc_accessops->scroll) {
		(*sc->sc_accessops->scroll)(sc->sc_accesscookie,
		    sc->sc_focus->scr_dconf->emulcookie, lines);
	}
}
#endif

static int
wsdisplay_delscreen(struct wsdisplay_softc *sc, int idx, int flags)
{
	struct wsscreen *scr;
	int s;
	void *cookie;

	if (idx < 0 || idx >= WSDISPLAY_MAXSCREEN)
		return EINVAL;
	if ((scr = sc->sc_scr[idx]) == NULL)
		return ENXIO;

	if ((scr->scr_dconf == &wsdisplay_console_conf && sc->sc_isconsole) ||
	    scr->scr_syncops ||
	    ((scr->scr_flags & SCR_OPEN) && !(flags & WSDISPLAY_DELSCR_FORCE)))
		return EBUSY;

	wsdisplay_closescreen(sc, scr);

	/*
	 * delete pointers, so neither device entries
	 * nor keyboard input can reference it anymore
	 */
	s = spltty();
	if (sc->sc_focus == scr) {
		sc->sc_focus = 0;
#ifdef WSDISPLAY_COMPAT_RAWKBD
		wsdisplay_update_rawkbd(sc, 0);
#endif
	}
	sc->sc_scr[idx] = 0;
	splx(s);

	/*
	 * Wake up processes waiting for the screen to
	 * be activated. Sleepers must check whether
	 * the screen still exists.
	 */
	if (scr->scr_flags & SCR_WAITACTIVE)
		wakeup(scr);

	/* save a reference to the graphics screen */
	cookie = scr->scr_dconf->emulcookie;

	wsscreen_detach(scr);

	(*sc->sc_accessops->free_screen)(sc->sc_accesscookie,
					 cookie);

	aprint_verbose_dev(sc->sc_dev, "screen %d deleted\n", idx);
	return 0;
}

/*
 * Autoconfiguration functions.
 */
int
wsdisplay_emul_match(device_t parent, cfdata_t match, void *aux)
{
	struct wsemuldisplaydev_attach_args *ap = aux;

	if (match->cf_loc[WSEMULDISPLAYDEVCF_CONSOLE] !=
	    WSEMULDISPLAYDEVCF_CONSOLE_DEFAULT) {
		/*
		 * If console-ness of device specified, either match
		 * exactly (at high priority), or fail.
		 */
		if (match->cf_loc[WSEMULDISPLAYDEVCF_CONSOLE] != 0 &&
		    ap->console != 0)
			return 10;
		else
			return 0;
	}

	/* If console-ness unspecified, it wins. */
	return 1;
}

void
wsdisplay_emul_attach(device_t parent, device_t self, void *aux)
{
	struct wsdisplay_softc *sc = device_private(self);
	struct wsemuldisplaydev_attach_args *ap = aux;

	sc->sc_dev = self;

	/* Don't allow more than one console to attach */
	if (wsdisplay_console_attached && ap->console)
		ap->console = 0;

	wsdisplay_common_attach(sc, ap->console,
	     device_cfdata(self)->cf_loc[WSEMULDISPLAYDEVCF_KBDMUX],
	     ap->scrdata, ap->accessops, ap->accesscookie);

	if (ap->console) {
		int maj;

		/* locate the major number */
		maj = cdevsw_lookup_major(&wsdisplay_cdevsw);

		cn_tab->cn_dev = makedev(maj, WSDISPLAYMINOR(device_unit(self),
					 0));
	}

	if (ap->console && wsdisplay_parked.unit != -1)
		wsdisplay_adopt(sc);
}

/*
 * Park the terminals of the console display sc, which is being detached
 * by force: each open screen's tty leaves its screen (which is then
 * deleted without hanging the tty up), and waits in wsdisplay_parked.
 * Screens no one has open are deleted as before.  Says whether the
 * console screen's tty was parked.
 */
static bool
wsdisplay_park(struct wsdisplay_softc *sc)
{
	struct wsscreen *scr;
	struct tty *tp;
	bool console = false;
	u_char *text[WSDISPLAY_MAXSCREEN];
	int i, s;

	/* Terminals parked before and never adopted: let them go.  */
	wsdisplay_unpark_all();

	for (i = 0; i < WSDISPLAY_MAXSCREEN; i++)
		text[i] = kmem_alloc(WSDISPLAY_PARKED_TEXT, KM_SLEEP);

	s = spltty();
	wsdisplay_parked.unit = device_unit(sc->sc_dev);
	wsdisplay_parked.focusidx = sc->sc_focus != NULL ? sc->sc_focusidx : 0;
	for (i = 0; i < WSDISPLAY_MAXSCREEN; i++) {
		scr = sc->sc_scr[i];
		wsdisplay_parked.tty[i] = NULL;
		if (scr == NULL || !WSSCREEN_HAS_TTY(scr) ||
		    (scr->scr_flags & SCR_OPEN) == 0)
			continue;
		tp = scr->scr_tty;
		wsdisplay_parked.tty[i] = tp;
		wsdisplay_parked.text[i] = text[i];
		wsdisplay_parked.textlen[i] = 0;
		text[i] = NULL;
		strlcpy(wsdisplay_parked.emul[i], WSSCREEN_HAS_EMULATOR(scr) ?
		    scr->scr_dconf->wsemul->name : "",
		    sizeof(wsdisplay_parked.emul[i]));
		scr->scr_tty = NULL;
		scr->scr_flags &= ~SCR_OPEN;
		if (scr->scr_dconf == &wsdisplay_console_conf)
			console = true;
		/* Nobody is left to end the hold of this screen. */
		if (scr->scr_hold_screen)
			tp->t_state &= ~TS_TIMEOUT;
	}
	splx(s);

	for (i = 0; i < WSDISPLAY_MAXSCREEN; i++) {
		if (text[i] != NULL)
			kmem_free(text[i], WSDISPLAY_PARKED_TEXT);
		/* Somebody may be waiting for output to drain. */
		if ((tp = wsdisplay_parked.tty[i]) != NULL)
			(*tp->t_oproc)(tp);
	}
	return console;
}

/*
 * The console display sc takes over the terminals parked by the one
 * before it: each goes into the screen of the same index (made if
 * missing), with the window size of its new screen.  Until a tty is in
 * its screen, the device entry points serve it as parked.
 */
static void
wsdisplay_adopt(struct wsdisplay_softc *sc)
{
	struct wsscreen *scr;
	struct tty *tp, *otp;
	struct winsize ws;
	const char *emul;
	u_char *text;
	size_t textlen;
	int i, s, n = 0;

	if (wsdisplay_parked.unit != device_unit(sc->sc_dev)) {
		/* The ttys' device numbers name another unit.  */
		wsdisplay_unpark_all();
		return;
	}

	for (i = 0; i < WSDISPLAY_MAXSCREEN; i++) {
		if ((tp = wsdisplay_parked.tty[i]) == NULL)
			continue;
		emul = wsdisplay_parked.emul[i][0] != '\0' ?
		    wsdisplay_parked.emul[i] : NULL;
		if (sc->sc_scr[i] == NULL)
			(void)wsdisplay_addscreen(sc, i, NULL, emul);
		if ((scr = sc->sc_scr[i]) == NULL || !WSSCREEN_HAS_TTY(scr)) {
			wsdisplay_hangup_tty(i);
			continue;
		}
		s = spltty();
		otp = scr->scr_tty;
		scr->scr_tty = tp;
		if (tp->t_state & TS_ISOPEN)
			scr->scr_flags |= SCR_OPEN;
		wsdisplay_parked.tty[i] = NULL;
		text = wsdisplay_parked.text[i];
		textlen = wsdisplay_parked.textlen[i];
		wsdisplay_parked.text[i] = NULL;
		splx(s);
		tty_detach(otp);
		tty_free(otp);

		if (WSSCREEN_HAS_EMULATOR(scr)) {
			ws = tp->t_winsize;
			ws.ws_row = scr->scr_dconf->scrdata->nrows;
			ws.ws_col = scr->scr_dconf->scrdata->ncols;
			/*
			 * Even if the size is the same: what the programs
			 * have drawn is gone, and this has them redraw.
			 */
			mutex_spin_enter(&tty_lock);
			tp->t_winsize = ws;
			ttysig(tp, TTYSIG_PG1, SIGWINCH);
			mutex_spin_exit(&tty_lock);
		}
		/* Draw what was written meanwhile.  */
		if (textlen > 0 && WSSCREEN_HAS_EMULATOR(scr) &&
		    !(scr->scr_flags & SCR_GRAPHICS))
			(*scr->scr_dconf->wsemul->output)(
			    scr->scr_dconf->wsemulcookie, text, textlen, 0);
		kmem_free(text, WSDISPLAY_PARKED_TEXT);
		(*tp->t_oproc)(tp);
		n++;
	}
	wsdisplay_parked.unit = -1;
	if (n > 0)
		aprint_normal_dev(sc->sc_dev, "took over %d terminal%s\n", n,
		    n == 1 ? "" : "s");
	if (sc->sc_scr[wsdisplay_parked.focusidx] != NULL &&
	    wsdisplay_parked.focusidx != sc->sc_focusidx)
		(void)wsdisplay_switch(sc->sc_dev, wsdisplay_parked.focusidx,
		    0);
}

/* Hang up and free every parked tty (no display will take them). */
static void
wsdisplay_unpark_all(void)
{
	int i;

	for (i = 0; i < WSDISPLAY_MAXSCREEN; i++)
		if (wsdisplay_parked.tty[i] != NULL)
			wsdisplay_hangup_tty(i);
	wsdisplay_parked.unit = -1;
}

/*
 * The parked tty of screen i, which no display takes: as
 * wsdisplay_closescreen, hang it up and revoke its device, then free
 * it.  It stays in its slot until the revoke is done, so that the
 * revoke's close reaches it (ttyclose wakes every sleeper, even on a
 * CLOCAL line the hangup leaves alone) and the calls in progress drain.
 * Not at raised IPL.
 */
static void
wsdisplay_hangup_tty(int i)
{
	struct tty *tp = wsdisplay_parked.tty[i];
	dev_t dev = tp->t_dev;
	int s;

	(*tp->t_linesw->l_modem)(tp, 0);
	if (dev != NODEV)
		vdevgone(major(dev), minor(dev), minor(dev), VCHR);
	s = spltty();
	wsdisplay_parked.tty[i] = NULL;
	splx(s);
	kmem_free(wsdisplay_parked.text[i], WSDISPLAY_PARKED_TEXT);
	wsdisplay_parked.text[i] = NULL;
	tty_detach(tp);
	tty_free(tp);
}

/*
 * Take the queued output of parked tty i.  When there is more than fits,
 * the oldest lines go; what is left starts with a whole line, so that no
 * second half of an escape sequence is drawn.
 */
static void
wsdisplay_parked_output(int i, struct tty *tp)
{
	u_char *const text = wsdisplay_parked.text[i], *p;
	size_t len = wsdisplay_parked.textlen[i], drop;
	int n, skip;

	while ((n = ndqb(&tp->t_outq, 0)) > 0) {
		skip = MAX(n - WSDISPLAY_PARKED_TEXT, 0);
		if (len + (n - skip) > WSDISPLAY_PARKED_TEXT) {
			drop = len + (n - skip) - WSDISPLAY_PARKED_TEXT;
			if (drop < len && (p = memchr(text + drop, '\n',
			    len - drop)) != NULL)
				drop = p + 1 - text;
			len -= drop;
			memmove(text, text + drop, len);
		}
		memcpy(text + len, tp->t_outq.c_cf + skip, n - skip);
		len += n - skip;
		ndflush(&tp->t_outq, n);
	}
	wsdisplay_parked.textlen[i] = len;
}

/* The parked tty of dev, if it waits for a display. */
static struct tty *
wsdisplay_parked_tty(dev_t dev)
{

	if (wsdisplay_parked.unit != (int)WSDISPLAYUNIT(dev) ||
	    WSDISPLAYSCREEN(dev) >= WSDISPLAY_MAXSCREEN)
		return NULL;
	return wsdisplay_parked.tty[WSDISPLAYSCREEN(dev)];
}

/* The console while the console screen's tty is parked. */
static int
wsdisplay_park_getc(dev_t dev)
{

	if (wsdisplay_ocn != NULL && wsdisplay_ocn->cn_getc != NULL)
		return (*wsdisplay_ocn->cn_getc)(wsdisplay_ocn->cn_dev);
	return -1;
}

static void
wsdisplay_park_putc(dev_t dev, int c)
{

	if (wsdisplay_ocn != NULL && wsdisplay_ocn->cn_putc != NULL)
		(*wsdisplay_ocn->cn_putc)(wsdisplay_ocn->cn_dev, c);
}

static void
wsdisplay_park_pollc(dev_t dev, int on)
{

	if (wsdisplay_ocn != NULL && wsdisplay_ocn->cn_pollc != NULL)
		(*wsdisplay_ocn->cn_pollc)(wsdisplay_ocn->cn_dev, on);
}

/* Print function (for parent devices). */
int
wsemuldisplaydevprint(void *aux, const char *pnp)
{
#if 0 /* -Wunused */
	struct wsemuldisplaydev_attach_args *ap = aux;
#endif

	if (pnp)
		aprint_normal("wsdisplay at %s", pnp);
#if 0 /* don't bother; it's ugly */
	aprint_normal(" console %d", ap->console);
#endif

	return UNCONF;
}

/*
 * The console display gives up being the console: the kernel's console
 * goes back to what it was before wsdisplay_cnattach (often nothing, or a
 * serial console), and another display may attach as the console later
 * (wsdisplay_cnattach, then attach with console set).  Used when a
 * console display is detached by force, as when a GPU driver takes over
 * the firmware framebuffer the console was drawn on.
 */
static void
wsdisplay_cnrelease(struct wsdisplay_softc *sc, bool parked)
{

	KASSERT(sc->sc_isconsole);
	KASSERT(wsdisplay_console_device == sc);

	if (cn_tab == &wsdisplay_cons) {
		if (parked) {
			wsdisplay_parkcons.cn_dev = wsdisplay_cons.cn_dev;
			cn_tab = &wsdisplay_parkcons;
		} else
			cn_tab = wsdisplay_ocn;
	}
#if NWSKBD > 0
	wskbd_release_console_display(sc->sc_dev);
#endif
	wsdisplay_console_device = NULL;
	wsdisplay_console_attached = 0;
	wsdisplay_console_initted = 0;
	sc->sc_isconsole = 0;
	aprint_normal_dev(sc->sc_dev, "no longer the console\n");
}

int
wsdisplay_emul_detach(device_t dev, int how)
{
	struct wsdisplay_softc *sc = device_private(dev);
	int flag, i, maj, mn, res;

	/* The console stays unless the detach is forced.  */
	if (sc->sc_isconsole) {
		if ((how & DETACH_FORCE) == 0)
			return EBUSY;
		/* Its terminals wait for the next console display.  */
		wsdisplay_cnrelease(sc, wsdisplay_park(sc));
	}

	flag = (how & DETACH_FORCE ? WSDISPLAY_DELSCR_FORCE : 0);
	for (i = 0; i < WSDISPLAY_MAXSCREEN; i++)
		if (sc->sc_scr[i]) {
			res = wsdisplay_delscreen(sc, i, flag);
			if (res)
				return res;
		}

	/*
	 * The status and the control node belong to no screen.  Wake
	 * whoever reads the status, close the nodes, and wait for all
	 * who use them.
	 */
	sc->sc_dying = true;
	(void)wsdisplay_stat_inject(dev, 0, 0);
	maj = cdevsw_lookup_major(&wsdisplay_cdevsw);
	mn = WSDISPLAYMINOR(device_unit(dev), WSDISPLAYSTATSCREEN);
	vdevgone(maj, mn, mn, VCHR);
	mn = WSDISPLAYMINOR(device_unit(dev), WSDISPLAYCTLSCREEN);
	vdevgone(maj, mn, mn, VCHR);

#if NWSKBD > 0 && NWSMUX > 0
	/* Keyboards in our mux must not point at us any more.  */
	if (sc->sc_input != NULL && sc->sc_input->me_dispdv == dev)
		(void)wsmux_set_display((struct wsmux_softc *)sc->sc_input,
		    NULL);
#endif

	cv_destroy(&sc->sc_flagscv);
	mutex_destroy(&sc->sc_flagsmtx);
	return 0;
}

int
wsdisplay_noemul_match(device_t parent, cfdata_t match, void *aux)
{
#if 0 /* -Wunused */
	struct wsdisplaydev_attach_args *ap = aux;
#endif

	/* Always match. */
	return 1;
}

void
wsdisplay_noemul_attach(device_t parent, device_t self, void *aux)
{
	struct wsdisplay_softc *sc = device_private(self);
	struct wsdisplaydev_attach_args *ap = aux;

	sc->sc_dev = self;

	wsdisplay_common_attach(sc, 0,
	    device_cfdata(self)->cf_loc[WSDISPLAYDEVCF_KBDMUX], NULL,
	    ap->accessops, ap->accesscookie);
}

static void
wsdisplay_swdone_cb(void *arg, int error, int waitok)
{
	struct wsdisplay_softc *sc = arg;

	mutex_enter(&sc->sc_flagsmtx);
	KASSERT(sc->sc_flags & SC_SWITCHPENDING);
	if (error)
		sc->sc_flags |= SC_SWITCHERROR;
	sc->sc_flags &= ~SC_SWITCHPENDING;
	cv_signal(&sc->sc_flagscv);
	mutex_exit(&sc->sc_flagsmtx);
}

static int
wsdisplay_dosync(struct wsdisplay_softc *sc, int attach)
{
	struct wsscreen *scr;
	int (*op)(void *, int, void (*)(void *, int, int), void *);
	int res;

	scr = sc->sc_focus;
	if (!scr || !scr->scr_syncops)
		return 0; /* XXX check SCR_GRAPHICS? */

	sc->sc_flags |= SC_SWITCHPENDING;
	sc->sc_flags &= ~SC_SWITCHERROR;
	if (attach)
		op = scr->scr_syncops->attach;
	else
		op = scr->scr_syncops->detach;
	res = (*op)(scr->scr_synccookie, 1, wsdisplay_swdone_cb, sc);
	if (res == EAGAIN) {
		/* wait for callback */
		mutex_enter(&sc->sc_flagsmtx);
		while (sc->sc_flags & SC_SWITCHPENDING)
			cv_wait_sig(&sc->sc_flagscv, &sc->sc_flagsmtx);
		mutex_exit(&sc->sc_flagsmtx);
		if (sc->sc_flags & SC_SWITCHERROR)
			return EIO; /* XXX pass real error */
	} else {
		sc->sc_flags &= ~SC_SWITCHPENDING;
		if (res)
			return res;
	}
	if (attach)
		sc->sc_flags |= SC_XATTACHED;
	else
		sc->sc_flags &= ~SC_XATTACHED;
	return 0;
}

int
wsdisplay_handlex(int resume)
{
	int i, res;
	device_t dv;

	for (i = 0; i < wsdisplay_cd.cd_ndevs; i++) {
		dv = device_lookup(&wsdisplay_cd, i);
		if (!dv)
			continue;
		res = wsdisplay_dosync(device_private(dv), resume);
		if (res)
			return res;
	}
	return 0;
}

static bool
wsdisplay_suspend(device_t dv, const pmf_qual_t *qual)
{
	struct wsdisplay_softc *sc = device_private(dv);
	struct wsscreen *scr = sc->sc_focus;

	if (sc->sc_flags & SC_XATTACHED) {
		KASSERT(scr);
		KASSERT(scr->scr_syncops);
	}

#if 1
	/*
	 * XXX X servers should have been detached earlier.
	 * pmf currently ignores our return value and suspends the system
	 * after device suspend failures. We try to avoid bigger damage
	 * and try to detach the X server here. This is not safe because
	 * other parts of the system which the X server deals with
	 * might already be suspended.
	 */
	if (sc->sc_flags & SC_XATTACHED) {
		printf("%s: emergency X server detach\n", device_xname(dv));
		wsdisplay_dosync(sc, 0);
	}
#endif
	return !(sc->sc_flags & SC_XATTACHED);
}

/* Print function (for parent devices). */
int
wsdisplaydevprint(void *aux, const char *pnp)
{
#if 0 /* -Wunused */
	struct wsdisplaydev_attach_args *ap = aux;
#endif

	if (pnp)
		aprint_normal("wsdisplay at %s", pnp);

	return UNCONF;
}

static void
wsdisplay_common_attach(struct wsdisplay_softc *sc, int console, int kbdmux,
	const struct wsscreen_list *scrdata,
	const struct wsdisplay_accessops *accessops,
	void *accesscookie)
{
	int i, start=0;
#if NWSKBD > 0
	struct wsevsrc *kme;
#if NWSMUX > 0
	struct wsmux_softc *mux;

	if (kbdmux >= 0)
		mux = wsmux_getmux(kbdmux);
	else
		mux = wsmux_create("dmux", device_unit(sc->sc_dev));
	sc->sc_input = &mux->sc_base;
	mux->sc_base.me_dispdv = sc->sc_dev;
	aprint_normal(" kbdmux %d", kbdmux);
#else
	if (kbdmux >= 0)
		aprint_normal(" (kbdmux ignored)");
#endif
#endif

	sc->sc_isconsole = console;

	if (console) {
		KASSERT(wsdisplay_console_initted);
		KASSERT(wsdisplay_console_device == NULL);

		sc->sc_scr[0] = wsscreen_attach(sc, 1, 0, 0, 0, 0, 0, 0);
		wsdisplay_console_device = sc;

		aprint_normal(": console (%s, %s emulation)",
		       wsdisplay_console_conf.scrdata->name,
		       wsdisplay_console_conf.wsemul->name);

#if NWSKBD > 0
		kme = wskbd_set_console_display(sc->sc_dev, sc->sc_input);
		if (kme != NULL)
			aprint_normal(", using %s", device_xname(kme->me_dv));
#if NWSMUX == 0
		sc->sc_input = kme;
#endif
#endif

		sc->sc_focusidx = 0;
		sc->sc_focus = sc->sc_scr[0];
		start = 1;

		wsdisplay_console_attached = 1;
	}
	aprint_normal("\n");
	aprint_naive("\n");

#if NWSKBD > 0 && NWSMUX > 0
	wsmux_set_display(mux, sc->sc_dev);
#endif

	mutex_init(&sc->sc_flagsmtx, MUTEX_DEFAULT, IPL_NONE);
	cv_init(&sc->sc_flagscv, "wssw");

	sc->sc_accessops = accessops;
	sc->sc_accesscookie = accesscookie;
	sc->sc_scrdata = scrdata;

#ifdef WSDISPLAY_SCROLLSUPPORT
	sc->sc_scroll_values = wsdisplay_default_scroll_values;
#endif

	/*
	 * Set up a number of virtual screens if wanted. The
	 * WSDISPLAYIO_ADDSCREEN ioctl is more flexible, so this code
	 * is for special cases like installation kernels.
	 */
	for (i = start; i < wsdisplay_defaultscreens; i++) {
		if (wsdisplay_addscreen(sc, i, 0, 0))
			break;
	}

	if (i > start)
		wsdisplay_addscreen_print(sc, start, i-start);

	if (!pmf_device_register(sc->sc_dev, wsdisplay_suspend, NULL))
		aprint_error_dev(sc->sc_dev,
		    "couldn't establish power handler\n");
}

void
wsdisplay_cnattach(const struct wsscreen_descr *type, void *cookie,
	int ccol, int crow, long defattr)
{
	const struct wsemul_ops *wsemul;

	KASSERT(wsdisplay_console_initted < 2);
	KASSERT(type->nrows > 0);
	KASSERT(type->ncols > 0);
	KASSERT(crow < type->nrows);
	KASSERT(ccol < type->ncols);

	wsdisplay_console_conf.emulops = type->textops;
	wsdisplay_console_conf.emulcookie = cookie;
	wsdisplay_console_conf.scrdata = type;

	wsemul = wsemul_pick(0); /* default */
	wsdisplay_console_conf.wsemul = wsemul;
	wsdisplay_console_conf.wsemulcookie = (*wsemul->cnattach)(type, cookie,
								  ccol, crow,
								  defattr);

	if (cn_tab != &wsdisplay_cons && cn_tab != &wsdisplay_parkcons) {
		wsdisplay_ocn = cn_tab;
#ifdef WSDISPLAY_MULTICONS
		if (wsdisplay_ocn != NULL) {
			cn_set_isconsole_func(wsdisplay_cn_isconsole);
			cn_set_mirror_func(wsdisplay_cn_mirror);
		}
#endif
	}

	if (wsdisplay_ocn != NULL && wsdisplay_ocn->cn_halt != NULL)
		wsdisplay_ocn->cn_halt(wsdisplay_ocn->cn_dev);

	cn_tab = &wsdisplay_cons;
	wsdisplay_console_initted = 2;
}

void
wsdisplay_preattach(const struct wsscreen_descr *type, void *cookie,
	int ccol, int crow, long defattr)
{
	const struct wsemul_ops *wsemul;

	KASSERT(!wsdisplay_console_initted);
	KASSERT(type->nrows > 0);
	KASSERT(type->ncols > 0);
	KASSERT(crow < type->nrows);
	KASSERT(ccol < type->ncols);

	wsdisplay_console_conf.emulops = type->textops;
	wsdisplay_console_conf.emulcookie = cookie;
	wsdisplay_console_conf.scrdata = type;

	wsemul = wsemul_pick(0); /* default */
	wsdisplay_console_conf.wsemul = wsemul;
	wsdisplay_console_conf.wsemulcookie = (*wsemul->cnattach)(type, cookie,
								  ccol, crow,
								  defattr);

	if (cn_tab != &wsdisplay_cons)
		wsdisplay_ocn = cn_tab;

	if (wsdisplay_ocn != NULL && wsdisplay_ocn->cn_halt != NULL)
		wsdisplay_ocn->cn_halt(wsdisplay_ocn->cn_dev);

	cn_tab = &wsdisplay_cons;
	wsdisplay_console_initted = 1;
}

void
wsdisplay_predetach(void)
{
	KASSERT(wsdisplay_console_initted == 1);

	cn_tab = wsdisplay_ocn;
	wsdisplay_console_initted = 0;
}

/*
 * A driver is taking over the hardware the console is drawn on (a GPU
 * driver replacing the firmware framebuffer).  An early console, one
 * that no wsdisplay has attached yet (wsdisplay_preattach or
 * wsdisplay_cnattach, as x86's early genfb console), must stop drawing
 * now; the driver's own display becomes the console later.  An attached
 * console display is let go by detaching it (wsdisplay_cnrelease); this
 * leaves it alone.  True if no display is the console afterwards, so the
 * new one may attach as the console (wsdisplay_cnattach).
 */
/*
 * Kernel console output, held while the display's screens change size:
 * messages still reach the message buffer (dmesg).
 */
static volatile bool wsdisplay_cn_held;
static volatile unsigned wsdisplay_cn_inflight;

/*
 * A screen's size changed (font, or the display's geometry): the
 * emulation takes the new rows and columns, and so does the tty, whose
 * foreground process group is told (SIGWINCH), as on TIOCSWINSZ.
 */
static void
wsdisplay_screen_resized(struct wsscreen *scr)
{
	struct tty *tp = scr->scr_tty;

	if (!WSSCREEN_HAS_EMULATOR(scr) ||
	    scr->scr_dconf->wsemul->resize == NULL)
		return;
	(*scr->scr_dconf->wsemul->resize)(scr->scr_dconf->wsemulcookie,
	    scr->scr_dconf->scrdata);
	if (tp == NULL)
		return;
	if (tp->t_winsize.ws_row == scr->scr_dconf->scrdata->nrows &&
	    tp->t_winsize.ws_col == scr->scr_dconf->scrdata->ncols)
		return;
	tp->t_winsize.ws_row = scr->scr_dconf->scrdata->nrows;
	tp->t_winsize.ws_col = scr->scr_dconf->scrdata->ncols;
	kpreempt_disable();
	ttysig(tp, TTYSIG_PG1, SIGWINCH);
	kpreempt_enable();
}

/*
 * wsdisplay_resize(dv, resize, arg)
 *
 *	The display's geometry changes (a new framebuffer, a new mode):
 *	with all output to its screens held -- each tty's output owned
 *	here (TS_BUSY), kernel console output dropped from the screen
 *	-- resize(arg) re-lays out the screens (vcons_resize), then the
 *	emulations and ttys take the new sizes and output resumes.
 *	May sleep.
 */
void
wsdisplay_resize(device_t dv, void (*resize)(void *), void *arg)
{
	struct wsdisplay_softc *sc = device_private(dv);
	struct wsscreen *scr;
	struct tty *tp;
	bool console = sc->sc_isconsole;
	int i;

	/* Take each screen's tty output.  */
	for (i = 0; i < WSDISPLAY_MAXSCREEN; i++) {
		if ((scr = sc->sc_scr[i]) == NULL ||
		    (tp = scr->scr_tty) == NULL)
			continue;
		mutex_spin_enter(&tty_lock);
		while (tp->t_state & TS_BUSY) {
			mutex_spin_exit(&tty_lock);
			kpause("wsresize", false, 1, NULL);
			mutex_spin_enter(&tty_lock);
		}
		tp->t_state |= TS_BUSY;
		mutex_spin_exit(&tty_lock);
	}
	/* Hold the kernel's console output, and wait out what is drawing. */
	if (console) {
		wsdisplay_cn_held = true;
		membar_sync();
		while (wsdisplay_cn_inflight != 0)
			kpause("wscnres", false, 1, NULL);
		membar_acquire();
	}

	(*resize)(arg);

	for (i = 0; i < WSDISPLAY_MAXSCREEN; i++) {
		if ((scr = sc->sc_scr[i]) == NULL)
			continue;
		wsdisplay_screen_resized(scr);
	}

	if (console) {
		membar_release();
		wsdisplay_cn_held = false;
	}
	for (i = 0; i < WSDISPLAY_MAXSCREEN; i++) {
		if ((scr = sc->sc_scr[i]) == NULL ||
		    (tp = scr->scr_tty) == NULL)
			continue;
		mutex_spin_enter(&tty_lock);
		tp->t_state &= ~TS_BUSY;
		mutex_spin_exit(&tty_lock);
		/* Output that waited meanwhile.  */
		wsdisplaystart(tp);
	}
}

/*
 * True while an early console display (wsdisplay_preattach or
 * wsdisplay_cnattach, no wsdisplay attached yet) holds the console: a
 * firmware framebuffer the next display driver may take over.
 */
bool
wsdisplay_cnearly(void)
{

	return wsdisplay_console_device == NULL &&
	    wsdisplay_console_initted != 0 && cn_tab == &wsdisplay_cons;
}

/*
 * True while the console waits for a display: the one it was on is gone.
 */
bool
wsdisplay_cnparked(void)
{

	return cn_tab == &wsdisplay_parkcons;
}

bool
wsdisplay_cnquiesce(void)
{

	if (wsdisplay_console_device != NULL)
		return false;
	if (wsdisplay_console_initted != 0) {
		cn_tab = wsdisplay_ocn;
		wsdisplay_console_initted = 0;
	}
	return true;
}

void
wsdisplay_cndetach(void)
{
	KASSERT(wsdisplay_console_initted == 2);

	cn_tab = wsdisplay_ocn;
	wsdisplay_console_initted = 0;
}

/*
 * Tty and cdevsw functions.
 */
int
wsdisplayopen(dev_t dev, int flag, int mode, struct lwp *l)
{
	struct wsdisplay_softc *sc;
	struct tty *tp;
	int newopen, error;
	struct wsscreen *scr;

	if ((tp = wsdisplay_parked_tty(dev)) != NULL)
		return wsdisplay_tty_open(tp, dev, flag, l);
	sc = device_lookup_private(&wsdisplay_cd, WSDISPLAYUNIT(dev));
	if (sc == NULL)			/* make sure it was attached */
		return ENXIO;

	/* No open may slip in after detach has closed these nodes. */
	if (sc->sc_dying)
		return ENXIO;

	if (ISWSDISPLAYSTAT(dev)) {
		wsevent_init(&sc->evar, l->l_proc);
		return 0;
	}

	if (ISWSDISPLAYCTL(dev))
		return 0;

	if (WSDISPLAYSCREEN(dev) >= WSDISPLAY_MAXSCREEN)
		return ENXIO;
	if ((scr = sc->sc_scr[WSDISPLAYSCREEN(dev)]) == NULL)
		return ENXIO;

	if (WSSCREEN_HAS_TTY(scr)) {
		tp = scr->scr_tty;
		newopen = (tp->t_state & TS_ISOPEN) == 0;
		error = wsdisplay_tty_open(tp, dev, flag, l);
		if (error)
			return error;

		if (newopen && WSSCREEN_HAS_EMULATOR(scr)) {
			/* set window sizes as appropriate, and reset
			 the emulation */
			tp->t_winsize.ws_row = scr->scr_dconf->scrdata->nrows;
			tp->t_winsize.ws_col = scr->scr_dconf->scrdata->ncols;

			/* wsdisplay_set_emulation() */
		}
	}

	scr->scr_flags |= SCR_OPEN;
	return 0;
}

/* Open the tty of a screen, or of a parked one. */
static int
wsdisplay_tty_open(struct tty *tp, dev_t dev, int flag, struct lwp *l)
{

	tp->t_oproc = wsdisplaystart;
	tp->t_param = wsdisplayparam;
	tp->t_dev = dev;

	if (kauth_authorize_device_tty(l->l_cred, KAUTH_DEVICE_TTY_OPEN, tp))
		return EBUSY;

	if ((tp->t_state & TS_ISOPEN) == 0) {
		ttychars(tp);
		tp->t_iflag = TTYDEF_IFLAG;
		tp->t_oflag = TTYDEF_OFLAG;
		tp->t_cflag = TTYDEF_CFLAG;
		tp->t_lflag = TTYDEF_LFLAG;
		tp->t_ispeed = tp->t_ospeed = TTYDEF_SPEED;
		wsdisplayparam(tp, &tp->t_termios);
		ttsetwater(tp);
	}
	tp->t_state |= TS_CARR_ON;

	return (*tp->t_linesw->l_open)(dev, tp);
}

int
wsdisplayclose(dev_t dev, int flag, int mode, struct lwp *l)
{
	device_t dv;
	struct wsdisplay_softc *sc;
	struct tty *tp;
	struct wsscreen *scr;

	if ((tp = wsdisplay_parked_tty(dev)) != NULL) {
		/* It waits for a display; it stays parked, closed.  */
		(*tp->t_linesw->l_close)(tp, flag);
		ttyclose(tp);
		return 0;
	}
	dv = device_lookup(&wsdisplay_cd, WSDISPLAYUNIT(dev));
	if (dv == NULL)
		return 0;
	sc = device_private(dv);

	if (ISWSDISPLAYSTAT(dev)) {
		wsevent_fini(&sc->evar);
		return 0;
	}

	if (ISWSDISPLAYCTL(dev))
		return 0;

	if ((scr = sc->sc_scr[WSDISPLAYSCREEN(dev)]) == NULL)
		return 0;

	if (WSSCREEN_HAS_TTY(scr)) {
		if (scr->scr_hold_screen) {
			int s;

			/* XXX RESET KEYBOARD LEDS, etc. */
			s = spltty();	/* avoid conflict with keyboard */
			wsdisplay_kbdholdscreen(dv, 0);
			splx(s);
		}
		tp = scr->scr_tty;
		(*tp->t_linesw->l_close)(tp, flag);
		ttyclose(tp);
	}

	if (scr->scr_syncops)
		(*scr->scr_syncops->destroy)(scr->scr_synccookie);

	if (WSSCREEN_HAS_EMULATOR(scr)) {
		scr->scr_flags &= ~(SCR_GRAPHICS | SCR_DUMBFB);
		(*scr->scr_dconf->wsemul->reset)(scr->scr_dconf->wsemulcookie,
						 WSEMUL_RESET);
		if (wsdisplay_clearonclose)
			(*scr->scr_dconf->wsemul->reset)
				(scr->scr_dconf->wsemulcookie,
				 WSEMUL_CLEARSCREEN);
	}

#ifdef WSDISPLAY_COMPAT_RAWKBD
	if (scr->scr_rawkbd) {
		int kbmode = WSKBD_TRANSLATED;
		(void)wsdisplay_internal_ioctl(sc, scr, WSKBDIO_SETMODE,
					       (void *)&kbmode, 0, l);
	}
#endif

	scr->scr_flags &= ~SCR_OPEN;

	return 0;
}

int
wsdisplayread(dev_t dev, struct uio *uio, int flag)
{
	struct wsdisplay_softc *sc;
	struct tty *tp;
	struct wsscreen *scr;
	int error;

	if ((tp = wsdisplay_parked_tty(dev)) != NULL)
		return (*tp->t_linesw->l_read)(tp, uio, flag);
	sc = device_lookup_private(&wsdisplay_cd, WSDISPLAYUNIT(dev));
	if (sc == NULL)
		return ENXIO;

	if (ISWSDISPLAYSTAT(dev)) {
		if (sc->sc_dying)
			return EIO;
		error = wsevent_read(&sc->evar, uio, flag);
		return error;
	}

	if (ISWSDISPLAYCTL(dev))
		return 0;

	if ((scr = sc->sc_scr[WSDISPLAYSCREEN(dev)]) == NULL)
		return ENXIO;

	if (!WSSCREEN_HAS_TTY(scr))
		return ENODEV;

	tp = scr->scr_tty;
	return (*tp->t_linesw->l_read)(tp, uio, flag);
}

int
wsdisplaywrite(dev_t dev, struct uio *uio, int flag)
{
	struct wsdisplay_softc *sc;
	struct tty *tp;
	struct wsscreen *scr;

	if ((tp = wsdisplay_parked_tty(dev)) != NULL)
		return (*tp->t_linesw->l_write)(tp, uio, flag);
	sc = device_lookup_private(&wsdisplay_cd, WSDISPLAYUNIT(dev));
	if (sc == NULL)
		return ENXIO;

	if (ISWSDISPLAYSTAT(dev)) {
		return 0;
	}

	if (ISWSDISPLAYCTL(dev))
		return 0;

	if ((scr = sc->sc_scr[WSDISPLAYSCREEN(dev)]) == NULL)
		return ENXIO;

	if (!WSSCREEN_HAS_TTY(scr))
		return ENODEV;

	tp = scr->scr_tty;
	return (*tp->t_linesw->l_write)(tp, uio, flag);
}

int
wsdisplaypoll(dev_t dev, int events, struct lwp *l)
{
	struct wsdisplay_softc *sc;
	struct tty *tp;
	struct wsscreen *scr;

	if ((tp = wsdisplay_parked_tty(dev)) != NULL)
		return (*tp->t_linesw->l_poll)(tp, events, l);
	sc = device_lookup_private(&wsdisplay_cd, WSDISPLAYUNIT(dev));
	if (sc == NULL)
		return POLLHUP;

	if (ISWSDISPLAYSTAT(dev))
		return wsevent_poll(&sc->evar, events, l);

	if (ISWSDISPLAYCTL(dev))
		return 0;

	if ((scr = sc->sc_scr[WSDISPLAYSCREEN(dev)]) == NULL)
		return POLLHUP;

	if (!WSSCREEN_HAS_TTY(scr))
		return POLLERR;

	tp = scr->scr_tty;
	return (*tp->t_linesw->l_poll)(tp, events, l);
}

int
wsdisplaykqfilter(dev_t dev, struct knote *kn)
{
	struct wsdisplay_softc *sc;
	struct wsscreen *scr;

	if (wsdisplay_parked_tty(dev) != NULL)
		return ttykqfilter(dev, kn);
	sc = device_lookup_private(&wsdisplay_cd, WSDISPLAYUNIT(dev));
	if (sc == NULL)
		return 1;

	if (ISWSDISPLAYCTL(dev))
		return 1;

	if ((scr = sc->sc_scr[WSDISPLAYSCREEN(dev)]) == NULL)
		return 1;


	if (WSSCREEN_HAS_TTY(scr))
		return ttykqfilter(dev, kn);
	else
		return 1;
}

struct tty *
wsdisplaytty(dev_t dev)
{
	struct wsdisplay_softc *sc;
	struct wsscreen *scr;
	struct tty *tp;

	if ((tp = wsdisplay_parked_tty(dev)) != NULL)
		return tp;
	sc = device_lookup_private(&wsdisplay_cd, WSDISPLAYUNIT(dev));
	if (sc == NULL)
		return NULL;

	if (ISWSDISPLAYSTAT(dev))
		panic("wsdisplaytty() on status device");

	if (ISWSDISPLAYCTL(dev))
		panic("wsdisplaytty() on ctl device");

	if ((scr = sc->sc_scr[WSDISPLAYSCREEN(dev)]) == NULL)
		return NULL;

	return scr->scr_tty;
}

int
wsdisplayioctl(dev_t dev, u_long cmd, void *data, int flag, struct lwp *l)
{
	device_t dv;
	struct wsdisplay_softc *sc;
	struct tty *tp;
	int error;
	struct wsscreen *scr;

	if ((tp = wsdisplay_parked_tty(dev)) != NULL) {
		/* Only tty ioctls while it waits for a display.  */
		error = (*tp->t_linesw->l_ioctl)(tp, cmd, data, flag, l);
		if (error != EPASSTHROUGH)
			return error;
		error = ttioctl(tp, cmd, data, flag, l);
		return error != EPASSTHROUGH ? error : ENXIO;
	}
	dv = device_lookup(&wsdisplay_cd, WSDISPLAYUNIT(dev));
	if (dv == NULL)
		return ENXIO;
	sc = device_private(dv);

#ifdef WSDISPLAY_COMPAT_USL
	error = wsdisplay_usl_ioctl1(dv, cmd, data, flag, l);
	if (error != EPASSTHROUGH)
		return error;
#endif

	if (ISWSDISPLAYSTAT(dev))
		return wsdisplay_stat_ioctl(sc, cmd, data, flag, l);

	if (ISWSDISPLAYCTL(dev))
		return wsdisplay_cfg_ioctl(sc, cmd, data, flag, l);

	if ((scr = sc->sc_scr[WSDISPLAYSCREEN(dev)]) == NULL)
		return ENXIO;

	if (WSSCREEN_HAS_TTY(scr)) {
		tp = scr->scr_tty;

		/* do the line discipline ioctls first */
		error = (*tp->t_linesw->l_ioctl)(tp, cmd, data, flag, l);
		if (error != EPASSTHROUGH)
			return error;

		/* then the tty ioctls */
		error = ttioctl(tp, cmd, data, flag, l);
		if (error != EPASSTHROUGH)
			return error;

		/* There's no line that a break could be on. */
		if (cmd == TIOCSBRK || cmd == TIOCCBRK)
			return 0;
	}

#ifdef WSDISPLAY_COMPAT_USL
	error = wsdisplay_usl_ioctl2(sc, scr, cmd, data, flag, l);
	if (error != EPASSTHROUGH)
		return error;
#endif

	return wsdisplay_internal_ioctl(sc, scr, cmd, data, flag, l);
}

int
wsdisplay_param(device_t dv, u_long cmd, struct wsdisplay_param *dp)
{
	struct wsdisplay_softc *sc = device_private(dv);
	return (*sc->sc_accessops->ioctl)(sc->sc_accesscookie,
	    sc->sc_focus->scr_dconf->emulcookie,
	    cmd, (void *)dp, 0, NULL);
}

int
wsdisplay_internal_ioctl(struct wsdisplay_softc *sc, struct wsscreen *scr,
	u_long cmd, void *data, int flag, struct lwp *l)
{
	int error;
	char namebuf[32];
	struct wsdisplay_font fd;
#ifdef WSDISPLAY_SCROLLSUPPORT
	struct wsdisplay_scroll_data *ksdp, *usdp;
#endif

#if NWSKBD > 0
	struct wsevsrc *inp;

#ifdef WSDISPLAY_COMPAT_RAWKBD
	switch (cmd) {
	case WSKBDIO_SETMODE:
		scr->scr_rawkbd = (*(int *)data == WSKBD_RAW);
		return wsdisplay_update_rawkbd(sc, scr);
	case WSKBDIO_GETMODE:
		*(int *)data = (scr->scr_rawkbd ?
				WSKBD_RAW : WSKBD_TRANSLATED);
		return 0;
	}
#endif
	inp = sc->sc_input;
	if (inp == NULL)
		return ENXIO;
	error = wsevsrc_display_ioctl(inp, cmd, data, flag, l);
	if (error != EPASSTHROUGH)
		return error;
#endif /* NWSKBD > 0 */

	switch (cmd) {
	case WSDISPLAYIO_GMODE:
		if (scr->scr_flags & SCR_GRAPHICS) {
			if (scr->scr_flags & SCR_DUMBFB)
				*(u_int *)data = WSDISPLAYIO_MODE_DUMBFB;
			else
				*(u_int *)data = WSDISPLAYIO_MODE_MAPPED;
		} else
			*(u_int *)data = WSDISPLAYIO_MODE_EMUL;
		return 0;

	case WSDISPLAYIO_GEMUL:
		if (!WSSCREEN_HAS_EMULATOR(scr))
			return ENXIO;
		strlcpy(((struct wsdisplay_emul *)data)->we_name,
		    scr->scr_dconf->wsemul->name,
		    sizeof(((struct wsdisplay_emul *)data)->we_name));
		return 0;

	case WSDISPLAYIO_SMODE:
#define d (*(int *)data)
		if (d != WSDISPLAYIO_MODE_EMUL &&
		    d != WSDISPLAYIO_MODE_MAPPED &&
		    d != WSDISPLAYIO_MODE_DUMBFB)
			return EINVAL;

	    if (WSSCREEN_HAS_EMULATOR(scr)) {
		    scr->scr_flags &= ~(SCR_GRAPHICS | SCR_DUMBFB);
		    if (d == WSDISPLAYIO_MODE_MAPPED ||
			d == WSDISPLAYIO_MODE_DUMBFB)
			    scr->scr_flags |= SCR_GRAPHICS |
				    ((d == WSDISPLAYIO_MODE_DUMBFB) ? SCR_DUMBFB : 0);
	    } else if (d == WSDISPLAYIO_MODE_EMUL)
		    return EINVAL;

	    (void)(*sc->sc_accessops->ioctl)(sc->sc_accesscookie,
	        scr->scr_dconf->emulcookie, cmd, data, flag, l);

	    return 0;
#undef d

#ifdef WSDISPLAY_SCROLLSUPPORT
#define	SETSCROLLLINES(dstp, srcp, dfltp)				\
    do {								\
	(dstp)->fastlines = ((srcp)->which &				\
			     WSDISPLAY_SCROLL_DOFASTLINES) ?		\
			     (srcp)->fastlines : (dfltp)->fastlines;	\
	(dstp)->slowlines = ((srcp)->which &				\
			     WSDISPLAY_SCROLL_DOSLOWLINES) ?		\
			     (srcp)->slowlines : (dfltp)->slowlines;	\
	(dstp)->which = WSDISPLAY_SCROLL_DOALL;				\
    } while (0)


	case WSDISPLAYIO_DSSCROLL:
		usdp = (struct wsdisplay_scroll_data *)data;
		ksdp = &sc->sc_scroll_values;
		SETSCROLLLINES(ksdp, usdp, ksdp);
		return 0;

	case WSDISPLAYIO_DGSCROLL:
		usdp = (struct wsdisplay_scroll_data *)data;
		ksdp = &sc->sc_scroll_values;
		SETSCROLLLINES(usdp, ksdp, ksdp);
		return 0;
#else
	case WSDISPLAYIO_DSSCROLL:
	case WSDISPLAYIO_DGSCROLL:
		return ENODEV;
#endif

	case WSDISPLAYIO_SFONT:
#define d ((struct wsdisplay_usefontdata *)data)
		if (!sc->sc_accessops->load_font)
			return EINVAL;
		if (d->name) {
			error = copyinstr(d->name, namebuf, sizeof(namebuf), 0);
			if (error)
				return error;
			fd.name = namebuf;
		} else
			fd.name = 0;
		fd.data = 0;
		error = (*sc->sc_accessops->load_font)(sc->sc_accesscookie,
					scr->scr_dconf->emulcookie, &fd);
		if (!error && WSSCREEN_HAS_EMULATOR(scr)) {
			(*scr->scr_dconf->wsemul->reset)
				(scr->scr_dconf->wsemulcookie, WSEMUL_SYNCFONT);
			wsdisplay_screen_resized(scr);
		}
		return error;
#undef d

#ifdef WSDISPLAY_CUSTOM_OUTPUT
	case WSDISPLAYIO_GMSGATTRS:
#define d ((struct wsdisplay_msgattrs *)data)
		(*scr->scr_dconf->wsemul->getmsgattrs)
		    (scr->scr_dconf->wsemulcookie, d);
		return 0;
#undef d

	case WSDISPLAYIO_SMSGATTRS: {
#define d ((struct wsdisplay_msgattrs *)data)
		int i;
		for (i = 0; i < WSDISPLAY_MAXSCREEN; i++)
			if (sc->sc_scr[i] != NULL)
				(*sc->sc_scr[i]->scr_dconf->wsemul->setmsgattrs)
				    (sc->sc_scr[i]->scr_dconf->wsemulcookie,
				     sc->sc_scr[i]->scr_dconf->scrdata,
				     d);
		}
		return 0;
#undef d
#else
	case WSDISPLAYIO_GMSGATTRS:
	case WSDISPLAYIO_SMSGATTRS:
		return ENODEV;
#endif
	case WSDISPLAYIO_SETVERSION:
		return wsevent_setversion(&sc->evar, *(int *)data);
	}

	/* check ioctls for display */
	return (*sc->sc_accessops->ioctl)(sc->sc_accesscookie,
	    scr->scr_dconf->emulcookie, cmd, data, flag, l);
}

int
wsdisplay_stat_ioctl(struct wsdisplay_softc *sc, u_long cmd, void *data,
	int flag, struct lwp *l)
{
	switch (cmd) {
	case WSDISPLAYIO_GETACTIVESCREEN:
		*(int*)data = wsdisplay_getactivescreen(sc);
		return 0;
	}

	return EPASSTHROUGH;
}

int
wsdisplay_cfg_ioctl(struct wsdisplay_softc *sc, u_long cmd, void *data,
	int flag, struct lwp *l)
{
	int error;
	char *type, typebuf[16], *emul, emulbuf[16];
	void *tbuf;
	u_int fontsz;
#if defined(COMPAT_14) && NWSKBD > 0
	struct wsmux_device wsmuxdata;
#endif
#if NWSKBD > 0
	struct wsevsrc *inp;
#endif

	switch (cmd) {
	case WSDISPLAYIO_ADDSCREEN:
#define d ((struct wsdisplay_addscreendata *)data)
		if (d->screentype) {
			error = copyinstr(d->screentype, typebuf,
					  sizeof(typebuf), 0);
			if (error)
				return error;
			type = typebuf;
		} else
			type = 0;
		if (d->emul) {
			error = copyinstr(d->emul, emulbuf, sizeof(emulbuf),0);
			if (error)
				return error;
			emul = emulbuf;
		} else
			emul = 0;

		if ((error = wsdisplay_addscreen(sc, d->idx, type, emul)) == 0)
			wsdisplay_addscreen_print(sc, d->idx, 0);
		return error;
#undef d
	case WSDISPLAYIO_DELSCREEN:
#define d ((struct wsdisplay_delscreendata *)data)
		return wsdisplay_delscreen(sc, d->idx, d->flags);
#undef d
	case WSDISPLAYIO_LDFONT:
#define d ((struct wsdisplay_font *)data)
		if (!sc->sc_accessops->load_font)
			return EINVAL;
		if (d->name) {
			error = copyinstr(d->name, typebuf, sizeof(typebuf), 0);
			if (error)
				return error;
			d->name = typebuf;
		} else
			d->name = "loaded"; /* ??? */
		fontsz = d->fontheight * d->stride * d->numchars;
		if (fontsz > WSDISPLAY_MAXFONTSZ) {
			d->name = NULL;
			return EINVAL;
		}

		tbuf = malloc(fontsz, M_DEVBUF, M_WAITOK);
		error = copyin(d->data, tbuf, fontsz);
		if (error) {
			d->name = NULL;
			free(tbuf, M_DEVBUF);
			return error;
		}
		d->data = tbuf;
		error =
		  (*sc->sc_accessops->load_font)(sc->sc_accesscookie, 0, d);
		d->name = NULL;
		free(tbuf, M_DEVBUF);
#undef d
		return error;

#if NWSKBD > 0
#ifdef COMPAT_14
	case _O_WSDISPLAYIO_SETKEYBOARD:
#define d ((struct wsdisplay_kbddata *)data)
		inp = sc->sc_input;
		if (inp == NULL)
			return ENXIO;
		switch (d->op) {
		case _O_WSDISPLAY_KBD_ADD:
			if (d->idx == -1) {
				d->idx = wskbd_pickfree();
				if (d->idx == -1)
					return ENXIO;
			}
			wsmuxdata.type = WSMUX_KBD;
			wsmuxdata.idx = d->idx;
			return wsevsrc_ioctl(inp, WSMUX_ADD_DEVICE,
			    &wsmuxdata, flag, l);
		case _O_WSDISPLAY_KBD_DEL:
			wsmuxdata.type = WSMUX_KBD;
			wsmuxdata.idx = d->idx;
			return wsevsrc_ioctl(inp, WSMUX_REMOVE_DEVICE,
			    &wsmuxdata, flag, l);
		default:
			return EINVAL;
		}
#undef d
#endif

	case WSMUXIO_ADD_DEVICE:
#define d ((struct wsmux_device *)data)
		if (d->idx == -1 && d->type == WSMUX_KBD)
			d->idx = wskbd_pickfree();
#undef d
		/* FALLTHROUGH */
	case WSMUXIO_INJECTEVENT:
	case WSMUXIO_REMOVE_DEVICE:
	case WSMUXIO_LIST_DEVICES:
		inp = sc->sc_input;
		if (inp == NULL)
			return ENXIO;
		return wsevsrc_ioctl(inp, cmd, data, flag, l);
#endif /* NWSKBD > 0 */

	}
	return EPASSTHROUGH;
}

int
wsdisplay_stat_inject(device_t dv, u_int type, int value)
{
	struct wsdisplay_softc *sc = device_private(dv);
	struct wseventvar *evar;
	struct wscons_event event;

	evar = &sc->evar;

	if (evar == NULL)
		return 0;

	if (evar->q == NULL)
		return 1;

	event.type = type;
	event.value = value;
	if (wsevent_inject(evar, &event, 1) != 0) {
		log(LOG_WARNING, "wsdisplay: event queue overflow\n");
		return 1;
	}

	return 0;
}

paddr_t
wsdisplaymmap(dev_t dev, off_t offset, int prot)
{
	struct wsdisplay_softc *sc;
	struct wsscreen *scr;

	sc = device_lookup_private(&wsdisplay_cd, WSDISPLAYUNIT(dev));
	if (sc == NULL)
		return -1;

	if (ISWSDISPLAYSTAT(dev))
		return -1;

	if (ISWSDISPLAYCTL(dev))
		return -1;

	if ((scr = sc->sc_scr[WSDISPLAYSCREEN(dev)]) == NULL)
		return -1;

	if (!(scr->scr_flags & SCR_GRAPHICS))
		return -1;

	/* pass mmap to display */
	return (*sc->sc_accessops->mmap)(sc->sc_accesscookie,
	    scr->scr_dconf->emulcookie, offset, prot);
}

void
wsdisplaystart(struct tty *tp)
{
	struct wsdisplay_softc *sc;
	struct wsscreen *scr;
	int s, n;
	u_char *tbuf;

	s = spltty();
	if (tp->t_state & (TS_TIMEOUT | TS_BUSY | TS_TTSTOP)) {
		splx(s);
		return;
	}
	sc = device_lookup_private(&wsdisplay_cd, WSDISPLAYUNIT(tp->t_dev));
	if (wsdisplay_parked_tty(tp->t_dev) == tp) {
		wsdisplay_parked_output(WSDISPLAYSCREEN(tp->t_dev), tp);
		(void)ttypull(tp);
		splx(s);
		return;
	}
	if (sc == NULL) {
		splx(s);
		return;
	}
	if ((scr = sc->sc_scr[WSDISPLAYSCREEN(tp->t_dev)]) == NULL ||
	    scr->scr_tty != tp) {
		splx(s);
		return;
	}

	if (scr->scr_hold_screen) {
		tp->t_state |= TS_TIMEOUT;
		splx(s);
		return;
	}
	tp->t_state |= TS_BUSY;
	splx(s);

#ifdef DIAGNOSTIC
	scr->scr_in_ttyoutput = 1;
#endif

	/*
	 * Drain output from ring buffer.
	 * The output will normally be in one contiguous chunk, but when the
	 * ring wraps, it will be in two pieces.. one at the end of the ring,
	 * the other at the start.  For performance, rather than loop here,
	 * we output one chunk, see if there's another one, and if so, output
	 * it too.
	 */

	n = ndqb(&tp->t_outq, 0);
	tbuf = tp->t_outq.c_cf;

	if (!(scr->scr_flags & SCR_GRAPHICS)) {
		KASSERT(WSSCREEN_HAS_EMULATOR(scr));
		(*scr->scr_dconf->wsemul->output)(scr->scr_dconf->wsemulcookie,
						  tbuf, n, 0);
#ifdef WSDISPLAY_MULTICONS
		if (wsdisplay_multicons_enable &&
		    scr->scr_dconf == &wsdisplay_console_conf &&
		    wsdisplay_ocn && wsdisplay_ocn->cn_putc) {
			for (int i = 0; i < n; i++)
				wsdisplay_ocn->cn_putc(
				    wsdisplay_ocn->cn_dev, tbuf[i]);
		}
#endif
	}
	ndflush(&tp->t_outq, n);

	if ((n = ndqb(&tp->t_outq, 0)) > 0) {
		tbuf = tp->t_outq.c_cf;

		if (!(scr->scr_flags & SCR_GRAPHICS)) {
			KASSERT(WSSCREEN_HAS_EMULATOR(scr));
			(*scr->scr_dconf->wsemul->output)
			    (scr->scr_dconf->wsemulcookie, tbuf, n, 0);

#ifdef WSDISPLAY_MULTICONS
			if (wsdisplay_multicons_enable &&
			    scr->scr_dconf == &wsdisplay_console_conf &&
			    wsdisplay_ocn && wsdisplay_ocn->cn_putc) {
				for (int i = 0; i < n; i++)
					wsdisplay_ocn->cn_putc(
					    wsdisplay_ocn->cn_dev, tbuf[i]);
			}
#endif
		}
		ndflush(&tp->t_outq, n);
	}

#ifdef DIAGNOSTIC
	scr->scr_in_ttyoutput = 0;
#endif

	s = spltty();
	tp->t_state &= ~TS_BUSY;
	/* Come back if there's more to do */
	if (ttypull(tp)) {
		tp->t_state |= TS_TIMEOUT;
		callout_schedule(&tp->t_rstrt_ch, (hz > 128) ? (hz / 128) : 1);
	}
	splx(s);
}

void
wsdisplaystop(struct tty *tp, int flag)
{
	int s;

	s = spltty();
	if (ISSET(tp->t_state, TS_BUSY))
		if (!ISSET(tp->t_state, TS_TTSTOP))
			SET(tp->t_state, TS_FLUSH);
	splx(s);
}

/* Set line parameters. */
int
wsdisplayparam(struct tty *tp, struct termios *t)
{

	tp->t_ispeed = t->c_ispeed;
	tp->t_ospeed = t->c_ospeed;
	tp->t_cflag = t->c_cflag;
	return 0;
}

/*
 * Callbacks for the emulation code.
 */
void
wsdisplay_emulbell(void *v)
{
	struct wsscreen *scr = v;

	if (scr == NULL)		/* console, before real attach */
		return;

	if (scr->scr_flags & SCR_GRAPHICS) /* can this happen? */
		return;

	(void) wsdisplay_internal_ioctl(scr->sc, scr, WSKBDIO_BELL, NULL,
					FWRITE, NULL);
}

void
wsdisplay_emulinput(void *v, const u_char *data, u_int count)
{
	struct wsscreen *scr = v;
	struct tty *tp;
	int (*ifcn)(int, struct tty *);

	if (v == NULL)			/* console, before real attach */
		return;

	if (scr->scr_flags & SCR_GRAPHICS) /* XXX can't happen */
		return;
	if (!WSSCREEN_HAS_TTY(scr))
		return;

	tp = scr->scr_tty;

	/*
	 * XXX bad hack to work around locking problems in tty.c:
	 * ttyinput() will try to lock again, causing deadlock.
	 * We assume that wsdisplay_emulinput() can only be called
	 * from within wsdisplaystart(), and thus the tty lock
	 * is already held. Use an entry point which doesn't lock.
	 */
	KASSERT(scr->scr_in_ttyoutput);
	ifcn = tp->t_linesw->l_rint;
	if (ifcn == ttyinput)
		ifcn = ttyinput_wlock;

	while (count-- > 0)
		(*ifcn)(*data++, tp);
}

/*
 * Calls from the keyboard interface.
 */
void
wsdisplay_kbdinput(device_t dv, keysym_t ks)
{
	struct wsdisplay_softc *sc = device_private(dv);
	struct wsscreen *scr;
	const char *dp;
	int count;
	struct tty *tp;

	KASSERT(sc != NULL);

	scr = sc->sc_focus;

	if (!scr || !WSSCREEN_HAS_TTY(scr))
		return;

	tp = scr->scr_tty;

	if (KS_GROUP(ks) == KS_GROUP_Plain && KS_VALUE(ks) <= 0x7f)
		(*tp->t_linesw->l_rint)(KS_VALUE(ks), tp);
	else if (WSSCREEN_HAS_EMULATOR(scr)) {
		count = (*scr->scr_dconf->wsemul->translate)
		    (scr->scr_dconf->wsemulcookie, ks, &dp);
		while (count-- > 0)
			(*tp->t_linesw->l_rint)((unsigned char)(*dp++), tp);
	}
}

#if defined(WSDISPLAY_COMPAT_RAWKBD)
int
wsdisplay_update_rawkbd(struct wsdisplay_softc *sc, struct wsscreen *scr)
{
#if NWSKBD > 0
	int s, raw, data, error;
	struct wsevsrc *inp;

	s = spltty();

	raw = (scr ? scr->scr_rawkbd : 0);

	if (scr != sc->sc_focus ||
	    sc->sc_rawkbd == raw) {
		splx(s);
		return 0;
	}

	data = raw ? WSKBD_RAW : WSKBD_TRANSLATED;
	inp = sc->sc_input;
	if (inp == NULL) {
		splx(s);
		return ENXIO;
	}
	error = wsevsrc_display_ioctl(inp, WSKBDIO_SETMODE, &data, 0, 0);
	if (!error)
		sc->sc_rawkbd = raw;
	splx(s);
	return error;
#else
	return 0;
#endif
}
#endif

static void
wsdisplay_switch3_cb(void *arg, int error, int waitok)
{
	device_t dv = arg;

	wsdisplay_switch3(dv, error, waitok);
}

static int
wsdisplay_switch3(device_t dv, int error, int waitok)
{
	struct wsdisplay_softc *sc = device_private(dv);
	int no;
	struct wsscreen *scr;

	if (!(sc->sc_flags & SC_SWITCHPENDING)) {
		aprint_error_dev(dv, "wsdisplay_switch3: not switching\n");
		return EINVAL;
	}

	no = sc->sc_screenwanted;
	if (no < 0 || no >= WSDISPLAY_MAXSCREEN)
		panic("wsdisplay_switch3: invalid screen %d", no);
	scr = sc->sc_scr[no];
	if (!scr) {
		aprint_error_dev(dv,
		    "wsdisplay_switch3: screen %d disappeared\n", no);
		error = ENXIO;
	}

	if (error) {
		/* try to recover, avoid recursion */

		if (sc->sc_oldscreen == WSDISPLAY_NULLSCREEN) {
			aprint_error_dev(dv, "wsdisplay_switch3: giving up\n");
			sc->sc_focus = 0;
#ifdef WSDISPLAY_COMPAT_RAWKBD
			wsdisplay_update_rawkbd(sc, 0);
#endif
			sc->sc_flags &= ~SC_SWITCHPENDING;
			return error;
		}

		sc->sc_screenwanted = sc->sc_oldscreen;
		sc->sc_oldscreen = WSDISPLAY_NULLSCREEN;
		return wsdisplay_switch1(dv, 0, waitok);
	}

	if (scr->scr_syncops && !error)
		sc->sc_flags |= SC_XATTACHED;

	sc->sc_flags &= ~SC_SWITCHPENDING;

	if (!error && (scr->scr_flags & SCR_WAITACTIVE))
		wakeup(scr);
	return error;
}

static void
wsdisplay_switch2_cb(void *arg, int error, int waitok)
{
	device_t dv = arg;

	wsdisplay_switch2(dv, error, waitok);
}

static int
wsdisplay_switch2(device_t dv, int error, int waitok)
{
	struct wsdisplay_softc *sc = device_private(dv);
	int no;
	struct wsscreen *scr;

	if (!(sc->sc_flags & SC_SWITCHPENDING)) {
		aprint_error_dev(dv, "wsdisplay_switch2: not switching\n");
		return EINVAL;
	}

	no = sc->sc_screenwanted;
	if (no < 0 || no >= WSDISPLAY_MAXSCREEN)
		panic("wsdisplay_switch2: invalid screen %d", no);
	scr = sc->sc_scr[no];
	if (!scr) {
		aprint_error_dev(dv,
		    "wsdisplay_switch2: screen %d disappeared\n", no);
		error = ENXIO;
	}

	if (error) {
		/* try to recover, avoid recursion */

		if (sc->sc_oldscreen == WSDISPLAY_NULLSCREEN) {
			aprint_error_dev(dv, "wsdisplay_switch2: giving up\n");
			sc->sc_focus = 0;
			sc->sc_flags &= ~SC_SWITCHPENDING;
			return error;
		}

		sc->sc_screenwanted = sc->sc_oldscreen;
		sc->sc_oldscreen = WSDISPLAY_NULLSCREEN;
		return wsdisplay_switch1(dv, 0, waitok);
	}

	sc->sc_focusidx = no;
	sc->sc_focus = scr;

#ifdef WSDISPLAY_COMPAT_RAWKBD
	(void) wsdisplay_update_rawkbd(sc, scr);
#endif
	/* keyboard map??? */

	if (scr->scr_syncops &&
	    !(sc->sc_isconsole && wsdisplay_cons_pollmode)) {
		error = (*scr->scr_syncops->attach)(scr->scr_synccookie, waitok,
						    wsdisplay_switch3_cb, dv);
		if (error == EAGAIN) {
			/* switch will be done asynchronously */
			return 0;
		}
	}

	return wsdisplay_switch3(dv, error, waitok);
}

static void
wsdisplay_switch1_cb(void *arg, int error, int waitok)
{
	device_t dv = arg;

	wsdisplay_switch1(dv, error, waitok);
}

static int
wsdisplay_switch1(device_t dv, int error, int waitok)
{
	struct wsdisplay_softc *sc = device_private(dv);
	int no;
	struct wsscreen *scr;

	if (!(sc->sc_flags & SC_SWITCHPENDING)) {
		aprint_error_dev(dv, "wsdisplay_switch1: not switching\n");
		return EINVAL;
	}

	no = sc->sc_screenwanted;
	if (no == WSDISPLAY_NULLSCREEN) {
		sc->sc_flags &= ~SC_SWITCHPENDING;
		if (!error) {
			sc->sc_flags &= ~SC_XATTACHED;
			sc->sc_focus = 0;
		}
		wakeup(sc);
		return error;
	}
	if (no < 0 || no >= WSDISPLAY_MAXSCREEN)
		panic("wsdisplay_switch1: invalid screen %d", no);
	scr = sc->sc_scr[no];
	if (!scr) {
		aprint_error_dev(dv,
		    "wsdisplay_switch1: screen %d disappeared\n", no);
		error = ENXIO;
	}

	if (error) {
		sc->sc_flags &= ~SC_SWITCHPENDING;
		return error;
	}

	sc->sc_flags &= ~SC_XATTACHED;

	error = (*sc->sc_accessops->show_screen)(sc->sc_accesscookie,
						 scr->scr_dconf->emulcookie,
						 waitok,
	  sc->sc_isconsole && wsdisplay_cons_pollmode ? 0 : wsdisplay_switch2_cb, dv);
	if (error == EAGAIN) {
		/* switch will be done asynchronously */
		return 0;
	}

	return wsdisplay_switch2(dv, error, waitok);
}

int
wsdisplay_switch(device_t dv, int no, int waitok)
{
	struct wsdisplay_softc *sc = device_private(dv);
	int s, res = 0;
	struct wsscreen *scr;

	if (no != WSDISPLAY_NULLSCREEN) {
		if ((no < 0 || no >= WSDISPLAY_MAXSCREEN))
			return EINVAL;
		if (sc->sc_scr[no] == NULL)
			return ENXIO;
	}

	wsdisplay_stat_inject(dv, WSCONS_EVENT_SCREEN_SWITCH, no);

	s = spltty();

	if ((sc->sc_focus && no == sc->sc_focusidx) ||
	    (sc->sc_focus == NULL && no == WSDISPLAY_NULLSCREEN)) {
		splx(s);
		return 0;
	}

	if (sc->sc_flags & SC_SWITCHPENDING) {
		splx(s);
		return EBUSY;
	}

	sc->sc_flags |= SC_SWITCHPENDING;
	sc->sc_screenwanted = no;

	splx(s);

	scr = sc->sc_focus;
	if (!scr) {
		sc->sc_oldscreen = WSDISPLAY_NULLSCREEN;
		return wsdisplay_switch1(dv, 0, waitok);
	} else
		sc->sc_oldscreen = sc->sc_focusidx;

	if (scr->scr_syncops) {
		if (!(sc->sc_flags & SC_XATTACHED) ||
		    (sc->sc_isconsole && wsdisplay_cons_pollmode)) {
			/* nothing to do here */
			return wsdisplay_switch1(dv, 0, waitok);
		}
		res = (*scr->scr_syncops->detach)(scr->scr_synccookie, waitok,
						  wsdisplay_switch1_cb, dv);
		if (res == EAGAIN) {
			/* switch will be done asynchronously */
			return 0;
		}
	} else if (scr->scr_flags & SCR_GRAPHICS) {
		/* no way to save state */
		res = EBUSY;
	}

	return wsdisplay_switch1(dv, res, waitok);
}

void
wsdisplay_reset(device_t dv, enum wsdisplay_resetops op)
{
	struct wsdisplay_softc *sc = device_private(dv);
	struct wsscreen *scr;

	KASSERT(sc != NULL);
	scr = sc->sc_focus;

	if (!scr)
		return;

	switch (op) {
	case WSDISPLAY_RESETEMUL:
		if (!WSSCREEN_HAS_EMULATOR(scr))
			break;
		(*scr->scr_dconf->wsemul->reset)(scr->scr_dconf->wsemulcookie,
						 WSEMUL_RESET);
		break;
	case WSDISPLAY_RESETCLOSE:
		wsdisplay_closescreen(sc, scr);
		break;
	}
}


bool
wsdisplay_isconsole(struct wsdisplay_softc *sc)
{
	return sc->sc_isconsole;
}

/*
 * Interface for (external) VT switch / process synchronization code
 */
int
wsscreen_attach_sync(struct wsscreen *scr, const struct wscons_syncops *ops,
	void *cookie)
{
	if (scr->scr_syncops) {
		/*
		 * The screen is already claimed.
		 * Check if the owner is still alive.
		 */
		if ((*scr->scr_syncops->check)(scr->scr_synccookie))
			return EBUSY;
	}
	scr->scr_syncops = ops;
	scr->scr_synccookie = cookie;
	if (scr == scr->sc->sc_focus)
		scr->sc->sc_flags |= SC_XATTACHED;
	return 0;
}

int
wsscreen_detach_sync(struct wsscreen *scr)
{
	if (!scr->scr_syncops)
		return EINVAL;
	scr->scr_syncops = 0;
	if (scr == scr->sc->sc_focus)
		scr->sc->sc_flags &= ~SC_XATTACHED;
	return 0;
}

int
wsscreen_lookup_sync(struct wsscreen *scr,
	const struct wscons_syncops *ops, /* used as ID */
	void **cookiep)
{
	if (!scr->scr_syncops || ops != scr->scr_syncops)
		return EINVAL;
	*cookiep = scr->scr_synccookie;
	return 0;
}

/*
 * Interface to virtual screen stuff
 */
int
wsdisplay_maxscreenidx(struct wsdisplay_softc *sc)
{
	return (WSDISPLAY_MAXSCREEN - 1);
}

int
wsdisplay_screenstate(struct wsdisplay_softc *sc, int idx)
{
	if (idx < 0 || idx >= WSDISPLAY_MAXSCREEN)
		return EINVAL;
	if (!sc->sc_scr[idx])
		return ENXIO;
	return ((sc->sc_scr[idx]->scr_flags & SCR_OPEN) ? EBUSY : 0);
}

int
wsdisplay_getactivescreen(struct wsdisplay_softc *sc)
{
	return (sc->sc_focus ? sc->sc_focusidx : WSDISPLAY_NULLSCREEN);
}

int
wsscreen_switchwait(struct wsdisplay_softc *sc, int no)
{
	struct wsscreen *scr;
	int s, res = 0;

	if (no == WSDISPLAY_NULLSCREEN) {
		s = spltty();
		while (sc->sc_focus && res == 0) {
			res = tsleep(sc, PCATCH, "wswait", 0);
		}
		splx(s);
		return res;
	}

	if (no < 0 || no >= WSDISPLAY_MAXSCREEN)
		return ENXIO;
	scr = sc->sc_scr[no];
	if (!scr)
		return ENXIO;

	s = spltty();
	if (scr != sc->sc_focus) {
		scr->scr_flags |= SCR_WAITACTIVE;
		res = tsleep(scr, PCATCH, "wswait", 0);
		if (scr != sc->sc_scr[no])
			res = ENXIO; /* disappeared in the meantime */
		else
			scr->scr_flags &= ~SCR_WAITACTIVE;
	}
	splx(s);
	return res;
}

void
wsdisplay_kbdholdscreen(device_t dv, int hold)
{
	struct wsdisplay_softc *sc = device_private(dv);
	struct wsscreen *scr;

	scr = sc->sc_focus;

	if (!scr)
		return;

	if (hold)
		scr->scr_hold_screen = 1;
	else {
		scr->scr_hold_screen = 0;
		callout_schedule(&scr->scr_tty->t_rstrt_ch, 0);
	}
}

#if NWSKBD > 0
void
wsdisplay_set_console_kbd(struct wsevsrc *src)
{
	if (wsdisplay_console_device == NULL) {
		src->me_dispdv = NULL;
		return;
	}
#if NWSMUX > 0
	if (wsmux_attach_sc((struct wsmux_softc *)
			    wsdisplay_console_device->sc_input, src)) {
		src->me_dispdv = NULL;
		return;
	}
#else
	wsdisplay_console_device->sc_input = src;
#endif
	src->me_dispdv = wsdisplay_console_device->sc_dev;
}
#endif /* NWSKBD > 0 */

/*
 * Console interface.
 */
void
wsdisplay_cnputc(dev_t dev, int i)
{
	struct wsscreen_internal *dc;
	u_char c = i;

	if (!wsdisplay_console_initted)
		return;

	if ((wsdisplay_console_device != NULL) &&
	    (wsdisplay_console_device->sc_scr[0] != NULL) &&
	    (wsdisplay_console_device->sc_scr[0]->scr_flags & SCR_GRAPHICS))
		return;

	/* Held while the display changes size (wsdisplay_resize).  */
	atomic_inc_uint(&wsdisplay_cn_inflight);
	membar_sync();
	if (wsdisplay_cn_held) {
		atomic_dec_uint(&wsdisplay_cn_inflight);
		return;
	}
	dc = &wsdisplay_console_conf;
	(*dc->wsemul->output)(dc->wsemulcookie, &c, 1, 1);
	membar_release();
	atomic_dec_uint(&wsdisplay_cn_inflight);

#ifdef WSDISPLAY_MULTICONS
	if (!wsdisplay_multicons_suspended &&
	    wsdisplay_multicons_enable && wsdisplay_ocn && wsdisplay_ocn->cn_putc)
		wsdisplay_ocn->cn_putc(wsdisplay_ocn->cn_dev, i);
#endif
}

static int
wsdisplay_getc(dev_t dev)
{
	int c;

	if (wsdisplay_cons_kbd_getc) {
		c = wsdisplay_cons_kbd_getc(wsdisplay_cons.cn_dev);
		if (c >= 0)
			return c;
	}

#ifdef WSDISPLAY_MULTICONS
	if (!wsdisplay_multicons_suspended &&
	    wsdisplay_multicons_enable && wsdisplay_ocn && wsdisplay_ocn->cn_getc) {
		c = wsdisplay_ocn->cn_getc(wsdisplay_ocn->cn_dev);
		if (c >= 0)
			return c;
	}
#endif
	return -1;
}

static void
wsdisplay_pollc(dev_t dev, int on)
{

	wsdisplay_cons_pollmode = on;

	/* notify to fb drivers */
	if (wsdisplay_console_device != NULL &&
	    wsdisplay_console_device->sc_accessops->pollc != NULL)
		(*wsdisplay_console_device->sc_accessops->pollc)
			(wsdisplay_console_device->sc_accesscookie, on);

	/* notify to kbd drivers */
	if (wsdisplay_cons_kbd_pollc)
		(*wsdisplay_cons_kbd_pollc)(NODEV, on);

#ifdef WSDISPLAY_MULTICONS
	/* notify to old console driver */
	if (!wsdisplay_multicons_suspended &&
	    wsdisplay_multicons_enable && wsdisplay_ocn && wsdisplay_ocn->cn_pollc)
		wsdisplay_ocn->cn_pollc(wsdisplay_ocn->cn_dev, on);
#endif
}

void
wsdisplay_set_cons_kbd(int (*get)(dev_t), void (*poll)(dev_t, int),
	void (*bell)(dev_t, u_int, u_int, u_int))
{
	wsdisplay_cons.cn_bell = bell;
	wsdisplay_cons_kbd_getc = get;
	wsdisplay_cons_kbd_pollc = poll;
}

void
wsdisplay_unset_cons_kbd(void)
{
	wsdisplay_cons.cn_bell = NULL;
	wsdisplay_cons_kbd_getc = NULL;
	wsdisplay_cons_kbd_pollc = NULL;
}

#ifdef WSDISPLAY_MULTICONS
void
wsdisplay_multicons_suspend(bool suspend)
{
	wsdisplay_multicons_suspended = suspend;
}
#endif

#ifdef WSDISPLAY_MULTICONS
SYSCTL_SETUP(sysctl_hw_wsdisplay_setup, "sysctl hw.wsdisplay subtree setup")
{
	const struct sysctlnode *wsdisplay_node;

	if (sysctl_createv(clog, 0, NULL, &wsdisplay_node,
	    CTLFLAG_PERMANENT,
	    CTLTYPE_NODE, "wsdisplay", NULL,
	    NULL, 0, NULL, 0,
	    CTL_HW, CTL_CREATE, CTL_EOL) != 0)
		return;

	sysctl_createv(clog, 0, NULL, NULL,
	    CTLFLAG_READWRITE,
	    CTLTYPE_BOOL, "multicons",
	    SYSCTL_DESCR("Enable wsdisplay multicons"),
	    NULL, 0, &wsdisplay_multicons_enable, 0,
	    CTL_HW, wsdisplay_node->sysctl_num, CTL_CREATE, CTL_EOL);
}
#endif
