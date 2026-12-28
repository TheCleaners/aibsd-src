/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Power profiles: one choice for the machine between speed and saving
 * energy, kern.power.profile.
 *
 * Three things are kept apart.  The choice is the administrator's, and
 * nothing else changes it.  What the AC adapters say is recorded whatever
 * the choice is, so that "auto" is right at once when it is chosen later.
 * The profile in force follows from the two and is not stored: with "auto"
 * it is power-saver when there are adapters and none of them is connected,
 * and else balanced.
 *
 * Whoever changes one of the two enqueues a task, which runs the hooks of
 * the subsystems that act on the profile and tells userland.  The task looks
 * at the state only once it runs, and a change after that look enqueues it
 * again: what was acted upon last is what is in force
 * (tests/models/kern/PowerProfile.tla).
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/device.h>
#include <sys/hook.h>
#include <sys/kernel.h>
#include <sys/mutex.h>
#include <sys/once.h>
#include <sys/power_profile.h>
#include <sys/sysctl.h>
#include <sys/syslog.h>
#include <sys/systm.h>
#include <sys/taskqueue.h>

#include <prop/proplib.h>

#define	POWER_PROFILE_AUTO	POWER_PROFILE_COUNT	/* a choice only */
#define	POWER_NAME_MAX		32
#define	POWER_SOURCES		8	/* AC adapters */

static const char * const power_names[] = {
	[POWER_PROFILE_SAVER] = "power-saver",
	[POWER_PROFILE_BALANCED] = "balanced",
	[POWER_PROFILE_PERFORMANCE] = "performance",
	[POWER_PROFILE_AUTO] = "auto",
};

/* The first is a name that desktops know from elsewhere. */
static const char * const power_degraded_names[] = {
	[POWER_DEGRADED_HEAT] = "high-operating-temperature",
	[POWER_DEGRADED_SENSOR] = "temperature-sensor-failed",
};

struct power_state {
	u_int		ps_choice;
	u_int		ps_effective;
	const char	*ps_degraded;
};

static void	power_task(void *, int);

/* No other lock is taken while this is held but a task queue's. */
static kmutex_t		power_lock;
static u_int		power_choice = POWER_PROFILE_AUTO;
static struct {
	const void	*ps_who;
	bool		ps_online;
}			power_sources[POWER_SOURCES];
static u_int		power_ndegraded[POWER_DEGRADED_COUNT];

static khook_list_t	*power_hooks;
static struct task	power_taskitem = TASK_INITIALIZER(0, power_task, NULL);
static ONCE_DECL(power_once);

static int
power_once_init(void)
{

	/* Soft interrupts come here too. */
	mutex_init(&power_lock, MUTEX_DEFAULT, IPL_SOFTCLOCK);
	power_hooks = simplehook_create(IPL_NONE, "powerprf");
	return 0;
}

/* True: there is an adapter; *onlinep: one of them is connected. */
static bool
power_adapter(bool *onlinep)
{
	bool any = false;
	u_int i;

	KASSERT(mutex_owned(&power_lock));
	*onlinep = false;
	for (i = 0; i < __arraycount(power_sources); i++) {
		if (power_sources[i].ps_who == NULL)
			continue;
		any = true;
		if (power_sources[i].ps_online)
			*onlinep = true;
	}
	return any;
}

static u_int
power_effective(void)
{
	bool online;

	KASSERT(mutex_owned(&power_lock));
	if (power_choice != POWER_PROFILE_AUTO)
		return power_choice;
	return power_adapter(&online) && !online ?
	    POWER_PROFILE_SAVER : POWER_PROFILE_BALANCED;
}

static void
power_look(struct power_state *ps)
{
	u_int i;

	RUN_ONCE(&power_once, power_once_init);
	mutex_enter(&power_lock);
	ps->ps_choice = power_choice;
	ps->ps_effective = power_effective();
	ps->ps_degraded = "";
	for (i = 0; i < POWER_DEGRADED_COUNT; i++) {
		if (power_ndegraded[i] != 0) {
			ps->ps_degraded = power_degraded_names[i];
			break;
		}
	}
	mutex_exit(&power_lock);
}

/* The profile in force. */
u_int
power_profile(void)
{
	struct power_state ps;

	power_look(&ps);
	return ps.ps_effective;
}

const char *
power_profile_name(u_int profile)
{

	KASSERT(profile < POWER_PROFILE_COUNT);
	return power_names[profile];
}

/* Tell the listeners of drvctl(4), devpubd(8) among them. */
static void
power_report(const struct power_state *ps)
{
	prop_dictionary_t ev;

	if ((ev = prop_dictionary_create()) == NULL)
		return;
	/* "device" is there because every event has one. */
	if (!prop_dictionary_set_string(ev, "device", "power") ||
	    !prop_dictionary_set_string(ev, "parent", "root") ||
	    !prop_dictionary_set_string(ev, "PROFILE",
	    power_names[ps->ps_choice]) ||
	    !prop_dictionary_set_string(ev, "EFFECTIVE",
	    power_names[ps->ps_effective]) ||
	    !prop_dictionary_set_string(ev, "DEGRADED", ps->ps_degraded) ||
	    (*devmon_insert_vec)("power-profile", ev) != 0)
		prop_object_release(ev);
}

/*
 * One at a time, and once more for a change while it runs.
 *
 * The hooks run even if the profile is the one seen the last time.  Each
 * asks by itself, and may have acted on another one that was in force for a
 * moment in between.
 */
static void
power_task(void *arg, int pending)
{
	static struct power_state last = {
		.ps_choice = POWER_PROFILE_AUTO,
		.ps_effective = POWER_PROFILE_BALANCED,
		.ps_degraded = "",
	};
	struct power_state now;

	power_look(&now);
	(void)simplehook_dohooks(power_hooks);
	if (now.ps_effective != last.ps_effective ||
	    now.ps_choice != last.ps_choice ||
	    now.ps_degraded != last.ps_degraded)
		power_report(&now);
	last = now;
}

/* Something changed: after the change, without the lock or with it. */
static void
power_kick(void)
{

	taskqueue_enqueue(taskqueue_thread, &power_taskitem);
}

/*
 * An AC adapter is connected, or is not.  who tells the adapters apart.
 * An adapter that never says anything does not exist here.
 */
void
power_source_set(const void *who, bool online)
{
	u_int i, slot = POWER_SOURCES;

	RUN_ONCE(&power_once, power_once_init);
	mutex_enter(&power_lock);
	for (i = 0; i < POWER_SOURCES; i++) {
		if (power_sources[i].ps_who == who) {
			slot = i;
			break;
		}
		if (power_sources[i].ps_who == NULL && slot == POWER_SOURCES)
			slot = i;
	}
	if (slot < POWER_SOURCES) {
		power_sources[slot].ps_who = who;
		power_sources[slot].ps_online = online;
	}
	mutex_exit(&power_lock);
	if (slot == POWER_SOURCES)
		log(LOG_WARNING, "power: more than %d AC adapters, "
		    "one is not heard\n", POWER_SOURCES);
	else
		power_kick();
}

/* The adapter's driver goes away. */
void
power_source_gone(const void *who)
{
	u_int i;

	RUN_ONCE(&power_once, power_once_init);
	mutex_enter(&power_lock);
	for (i = 0; i < POWER_SOURCES; i++) {
		if (power_sources[i].ps_who == who)
			power_sources[i].ps_who = NULL;
	}
	mutex_exit(&power_lock);
	power_kick();
}

/*
 * A reason why the machine does not reach what its profile allows, comes
 * or goes.  Each caller takes back what it gave.
 */
void
power_degraded(u_int reason, bool on)
{

	KASSERT(reason < POWER_DEGRADED_COUNT);
	RUN_ONCE(&power_once, power_once_init);
	mutex_enter(&power_lock);
	if (on)
		power_ndegraded[reason]++;
	else {
		KASSERT(power_ndegraded[reason] != 0);
		power_ndegraded[reason]--;
	}
	mutex_exit(&power_lock);
	power_kick();
}

khook_t *
power_profile_hook_establish(void (*func)(void *), void *arg)
{

	RUN_ONCE(&power_once, power_once_init);
	return simplehook_establish(power_hooks, func, arg);
}

/* On return the hook does not run and will not. */
void
power_profile_hook_disestablish(khook_t *hook)
{

	simplehook_disestablish(power_hooks, hook, NULL);
}

/*
 * The choice.  Sysctl lets one writer in at a time, so the old value that a
 * writer is given is the one that its new value replaces.
 */
static int
power_sysctl_profile(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct power_state ps;
	char buf[POWER_NAME_MAX];
	int error;
	u_int i;

	power_look(&ps);
	strlcpy(buf, power_names[ps.ps_choice], sizeof(buf));
	node.sysctl_data = buf;
	node.sysctl_size = sizeof(buf);
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	for (i = 0; i < __arraycount(power_names); i++) {
		if (strcmp(buf, power_names[i]) == 0) {
			mutex_enter(&power_lock);
			power_choice = i;
			mutex_exit(&power_lock);
			power_kick();
			return 0;
		}
	}
	return EINVAL;
}

static int
power_sysctl_state(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct power_state ps;
	char buf[POWER_NAME_MAX];
	const char *val;
	bool any, online;

	power_look(&ps);
	if (strcmp(node.sysctl_name, "effective") == 0)
		val = power_names[ps.ps_effective];
	else if (strcmp(node.sysctl_name, "degraded") == 0)
		val = ps.ps_degraded;
	else {
		mutex_enter(&power_lock);
		any = power_adapter(&online);
		mutex_exit(&power_lock);
		val = !any ? "unknown" : online ? "mains" : "battery";
	}
	strlcpy(buf, val, sizeof(buf));
	node.sysctl_data = buf;
	node.sysctl_size = strlen(buf) + 1;
	return sysctl_lookup(SYSCTLFN_CALL(&node));
}

static char power_available[] = "auto power-saver balanced performance";

SYSCTL_SETUP(sysctl_power_setup, "kern.power")
{
	const struct sysctlnode *root;

	RUN_ONCE(&power_once, power_once_init);
	if (sysctl_createv(clog, 0, NULL, &root, CTLFLAG_PERMANENT,
	    CTLTYPE_NODE, "power", SYSCTL_DESCR("Speed or saving energy"),
	    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL) != 0)
		return;
	sysctl_createv(clog, 0, &root, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
	    CTLTYPE_STRING, "profile",
	    SYSCTL_DESCR("The profile chosen: auto, power-saver, balanced or "
	    "performance"),
	    power_sysctl_profile, 0, NULL, POWER_NAME_MAX,
	    CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &root, NULL, CTLFLAG_PERMANENT,
	    CTLTYPE_STRING, "effective",
	    SYSCTL_DESCR("The profile in force"),
	    power_sysctl_state, 0, NULL, POWER_NAME_MAX, CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &root, NULL, CTLFLAG_PERMANENT,
	    CTLTYPE_STRING, "degraded",
	    SYSCTL_DESCR("Why the machine is slower than the profile allows, "
	    "or empty"),
	    power_sysctl_state, 0, NULL, POWER_NAME_MAX, CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &root, NULL, CTLFLAG_PERMANENT,
	    CTLTYPE_STRING, "source",
	    SYSCTL_DESCR("mains, battery, or unknown where no AC adapter "
	    "reports"),
	    power_sysctl_state, 0, NULL, POWER_NAME_MAX, CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &root, NULL, CTLFLAG_PERMANENT,
	    CTLTYPE_STRING, "available",
	    SYSCTL_DESCR("What kern.power.profile takes"),
	    NULL, 0, power_available, sizeof(power_available),
	    CTL_CREATE, CTL_EOL);
}
