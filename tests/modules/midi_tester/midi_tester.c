/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * A MIDI port without hardware, for tests of midi(4) and sequencer(4).  Its
 * device fakemidi0 gets a midi device, which plays a note over and over
 * while it is open, and swallows what is written to it.  Properties:
 *
 *	fail=true	the first open fails
 *	slow=true	an open takes a second
 *
 * kern.midi_tester_bad counts the closes that came while the port was not
 * open, or was still being opened.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/audioio.h>
#include <sys/callout.h>
#include <sys/condvar.h>
#include <sys/device.h>
#include <sys/kernel.h>
#include <sys/midiio.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/sysctl.h>
#include <sys/systm.h>

#include <dev/midi_if.h>

#include <prop/proplib.h>

MODULE(MODULE_CLASS_MISC, midi_tester, NULL);

struct fakemidi_softc {
	device_t	sc_dev;
	char		sc_name[16];
	kmutex_t	sc_lock;
	kcondvar_t	sc_cv;
	callout_t	sc_callout;
	bool		sc_open;
	void		(*sc_in)(void *, int);
	void		*sc_arg;
};

static struct sysctllog *midi_tester_log;
static int midi_tester_bad;
static bool midi_tester_fail;
static bool midi_tester_slow;

static int
fakemidi_open(void *cookie, int flags, void (*in)(void *, int),
    void (*out)(void *), void *arg)
{
	struct fakemidi_softc *sc = cookie;

	KASSERT(mutex_owned(&sc->sc_lock));

	if (midi_tester_fail) {
		midi_tester_fail = false;
		return EIO;
	}
	if (midi_tester_slow)
		(void)cv_timedwait(&sc->sc_cv, &sc->sc_lock, hz);

	sc->sc_in = in;
	sc->sc_arg = arg;
	sc->sc_open = true;
	callout_schedule(&sc->sc_callout, 1);
	return 0;
}

static void
fakemidi_close(void *cookie)
{
	struct fakemidi_softc *sc = cookie;

	KASSERT(mutex_owned(&sc->sc_lock));

	if (!sc->sc_open) {
		midi_tester_bad++;
		return;
	}
	sc->sc_open = false;
	callout_halt(&sc->sc_callout, &sc->sc_lock);
}

static int
fakemidi_output(void *cookie, int data)
{

	return 0;
}

static void
fakemidi_getinfo(void *cookie, struct midi_info *mi)
{
	struct fakemidi_softc *sc = cookie;

	mi->name = sc->sc_name;
	mi->props = MIDI_PROP_CAN_INPUT;
}

static void
fakemidi_get_locks(void *cookie, kmutex_t **intr, kmutex_t **thread)
{
	struct fakemidi_softc *sc = cookie;

	*intr = &sc->sc_lock;
	*thread = &sc->sc_lock;
}

static const struct midi_hw_if fakemidi_hw_if = {
	.open = fakemidi_open,
	.close = fakemidi_close,
	.output = fakemidi_output,
	.getinfo = fakemidi_getinfo,
	.get_locks = fakemidi_get_locks,
};

static void
fakemidi_play(void *cookie)
{
	struct fakemidi_softc *sc = cookie;
	static const uint8_t note[] = { MIDI_NOTEON, 60, 64 };
	size_t i;

	mutex_enter(&sc->sc_lock);
	if (sc->sc_open) {
		for (i = 0; i < __arraycount(note); i++)
			(*sc->sc_in)(sc->sc_arg, note[i]);
		callout_schedule(&sc->sc_callout, 1);
	}
	mutex_exit(&sc->sc_lock);
}

static int
fakemidi_match(device_t parent, cfdata_t cf, void *aux)
{

	return 1;
}

static void
fakemidi_attach(device_t parent, device_t self, void *aux)
{
	struct fakemidi_softc *sc = device_private(self);

	aprint_naive("\n");
	aprint_normal(": MIDI port for tests\n");

	sc->sc_dev = self;
	strlcpy(sc->sc_name, "Fake MIDI", sizeof(sc->sc_name));
	mutex_init(&sc->sc_lock, MUTEX_DEFAULT, IPL_SOFTCLOCK);
	cv_init(&sc->sc_cv, "fakemidi");
	callout_init(&sc->sc_callout, CALLOUT_MPSAFE);
	callout_setfunc(&sc->sc_callout, fakemidi_play, sc);
	(void)midi_attach_mi(&fakemidi_hw_if, sc, self);
}

static int
fakemidi_detach(device_t self, int flags)
{
	struct fakemidi_softc *sc = device_private(self);
	int error;

	error = config_detach_children(self, flags);
	if (error)
		return error;

	callout_halt(&sc->sc_callout, NULL);
	callout_destroy(&sc->sc_callout);
	cv_destroy(&sc->sc_cv);
	mutex_destroy(&sc->sc_lock);
	/* Whoever still uses the name shall be noticed. */
	strlcpy(sc->sc_name, "gone", sizeof(sc->sc_name));
	return 0;
}

CFATTACH_DECL_NEW(fakemidi, sizeof(struct fakemidi_softc), fakemidi_match,
    fakemidi_attach, fakemidi_detach, NULL);

static const struct cfiattrdata fakemidi_midibus = {
	"midibus", 0, {
		{ NULL, NULL, 0 },
	}
};
static const struct cfiattrdata * const fakemidi_attrs[] = {
	&fakemidi_midibus, NULL
};
static CFDRIVER_DECL(fakemidi, DV_DULL, fakemidi_attrs);

static struct cfdata fakemidi_cfdata = {
	.cf_name = "fakemidi",
	.cf_atname = "fakemidi",
	.cf_unit = 0,
	.cf_fstate = FSTATE_STAR,
};

static int
midi_tester_fini(void)
{
	device_t dev;
	int error;

	/* This gives up the reference. */
	dev = device_lookup_acquire(&fakemidi_cd, 0);
	if (dev != NULL) {
		KERNEL_LOCK(1, NULL);
		error = config_detach_release(dev, DETACH_FORCE);
		KERNEL_UNLOCK_ONE(NULL);
		if (error)
			return error;
	}
	error = config_cfattach_detach("fakemidi", &fakemidi_ca);
	if (error)
		return error;
	error = config_cfdriver_detach(&fakemidi_cd);
	if (error)
		return error;
	sysctl_teardown(&midi_tester_log);
	return 0;
}

static int
midi_tester_modcmd(modcmd_t cmd, void *arg)
{
	prop_dictionary_t props = arg;
	int error;

	switch (cmd) {
	case MODULE_CMD_INIT:
		if (props != NULL) {
			prop_dictionary_get_bool(props, "fail",
			    &midi_tester_fail);
			prop_dictionary_get_bool(props, "slow",
			    &midi_tester_slow);
		}
		error = config_cfdriver_attach(&fakemidi_cd);
		if (error)
			return error;
		error = config_cfattach_attach("fakemidi", &fakemidi_ca);
		if (error) {
			config_cfdriver_detach(&fakemidi_cd);
			return error;
		}
		(void)sysctl_createv(&midi_tester_log, 0, NULL, NULL,
		    0, CTLTYPE_INT, "midi_tester_bad",
		    SYSCTL_DESCR("Closes of a port that was not open"),
		    NULL, 0, &midi_tester_bad, 0,
		    CTL_KERN, CTL_CREATE, CTL_EOL);
		if (config_attach_pseudo(&fakemidi_cfdata) == NULL) {
			(void)midi_tester_fini();
			return ENXIO;
		}
		return 0;
	case MODULE_CMD_FINI:
		return midi_tester_fini();
	case MODULE_CMD_AUTOUNLOAD:
		return EBUSY;
	default:
		return ENOTTY;
	}
}
