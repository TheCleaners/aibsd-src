/*	$NetBSD$	*/
/*	$OpenBSD: bcmstbintc.c,v 1.1 2025/09/08 19:31:04 kettenis Exp $	*/

/*
 * Copyright (c) 2025 Mark Kettenis <kettenis@openbsd.org>
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

/*
 * Broadcom set-top-box second-level interrupt controllers: 32 inputs
 * behind one interrupt of the parent controller, each masked and
 * unmasked through mask set and clear registers.
 *
 *	"brcm,l2-intc" (BCM2711's always-on block, "brcm,bcm2711-l2-intc",
 *	which carries the HDMI controllers' hot-plug and CEC interrupts):
 *	edge-latched, with status, set and clear registers ahead of the
 *	mask registers; a pending input is cleared before its handler runs.
 *
 *	"brcm,bcm7271-l2-intc": level, status and the mask registers only.
 *
 * The parent interrupt is established once, at the highest level a
 * child may ask for (IPL_VM); every handler runs there, those that are
 * not MP-safe under the kernel lock.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/bitops.h>
#include <sys/bus.h>
#include <sys/device.h>
#include <sys/intr.h>
#include <sys/kmem.h>
#include <sys/mutex.h>
#include <sys/systm.h>
#include <sys/xcall.h>

#include <dev/fdt/fdtvar.h>

#define	BCMSTB_INTC_NIRQ	32

/* Register offsets of each layout.  */
struct bcmstb_intc_regs {
	bus_size_t	status;
	bus_size_t	clear;		/* edge only: write 1 to clear */
	bus_size_t	mask_status;
	bus_size_t	mask_set;
	bus_size_t	mask_clear;
	bool		edge;
};

static const struct bcmstb_intc_regs bcmstb_intc_edge = {
	.status = 0x00, .clear = 0x08,
	.mask_status = 0x0c, .mask_set = 0x10, .mask_clear = 0x14,
	.edge = true,
};

static const struct bcmstb_intc_regs bcmstb_intc_level = {
	.status = 0x00,
	.mask_status = 0x04, .mask_set = 0x08, .mask_clear = 0x0c,
	.edge = false,
};

static const struct device_compatible_entry compat_data[] = {
	{ .compat = "brcm,l2-intc",		.data = &bcmstb_intc_edge },
	{ .compat = "brcm,bcm7271-l2-intc",	.data = &bcmstb_intc_level },
	DEVICE_COMPAT_EOL
};

struct bcmstb_intc_softc;

struct bcmstb_intc_ih {
	struct bcmstb_intc_softc *ih_sc;
	int			(*ih_func)(void *);
	void			*ih_arg;
	u_int			ih_irq;
	bool			ih_mpsafe;
};

struct bcmstb_intc_softc {
	device_t		sc_dev;
	int			sc_phandle;
	bus_space_tag_t		sc_bst;
	bus_space_handle_t	sc_bsh;
	const struct bcmstb_intc_regs *sc_regs;
	uint32_t		sc_inputs;	/* the inputs it has */
	void			*sc_ih;
	kmutex_t		sc_lock;	/* sc_handlers, mask writes */
	struct bcmstb_intc_ih	*sc_handlers[BCMSTB_INTC_NIRQ];
};

#define	RD4(sc, reg)							\
	bus_space_read_4((sc)->sc_bst, (sc)->sc_bsh, (reg))
#define	WR4(sc, reg, val)						\
	bus_space_write_4((sc)->sc_bst, (sc)->sc_bsh, (reg), (val))

static int	bcmstb_intc_match(device_t, cfdata_t, void *);
static void	bcmstb_intc_attach(device_t, device_t, void *);

CFATTACH_DECL_NEW(bcmstbintc, sizeof(struct bcmstb_intc_softc),
    bcmstb_intc_match, bcmstb_intc_attach, NULL, NULL);

static int
bcmstb_intc_intr(void *arg)
{
	struct bcmstb_intc_softc * const sc = arg;
	const struct bcmstb_intc_regs * const r = sc->sc_regs;
	struct bcmstb_intc_ih *ih;
	uint32_t pending;
	int handled = 0;
	u_int irq;

	pending = RD4(sc, r->status) & ~RD4(sc, r->mask_status);
	if (pending == 0)
		return 0;
	if (r->edge)
		WR4(sc, r->clear, pending);

	while (pending != 0) {
		irq = ffs32(pending) - 1;
		pending &= ~__BIT(irq);
		/* Handlers come and go only with their input masked.  */
		if ((ih = atomic_load_consume(&sc->sc_handlers[irq])) == NULL)
			continue;
		if (!ih->ih_mpsafe)
			KERNEL_LOCK(1, NULL);
		handled |= (*ih->ih_func)(ih->ih_arg);
		if (!ih->ih_mpsafe)
			KERNEL_UNLOCK_ONE(NULL);
	}
	return handled != 0;
}

static void *
bcmstb_intc_establish(device_t dev, u_int *specifier, int ipl, int flags,
    int (*func)(void *), void *arg, const char *xname)
{
	struct bcmstb_intc_softc * const sc = device_private(dev);
	const u_int irq = be32toh(specifier[0]);
	struct bcmstb_intc_ih *ih;

	if (irq >= BCMSTB_INTC_NIRQ || (sc->sc_inputs & __BIT(irq)) == 0 ||
	    ipl > IPL_VM)
		return NULL;

	ih = kmem_zalloc(sizeof(*ih), KM_SLEEP);
	ih->ih_sc = sc;
	ih->ih_func = func;
	ih->ih_arg = arg;
	ih->ih_irq = irq;
	ih->ih_mpsafe = (flags & FDT_INTR_MPSAFE) != 0;

	mutex_enter(&sc->sc_lock);
	if (sc->sc_handlers[irq] != NULL) {
		mutex_exit(&sc->sc_lock);
		kmem_free(ih, sizeof(*ih));
		return NULL;
	}
	atomic_store_release(&sc->sc_handlers[irq], ih);
	if (sc->sc_regs->edge)		/* not what happened before */
		WR4(sc, sc->sc_regs->clear, __BIT(irq));
	WR4(sc, sc->sc_regs->mask_clear, __BIT(irq));
	mutex_exit(&sc->sc_lock);

	return ih;
}

static void
bcmstb_intc_disestablish(device_t dev, void *cookie)
{
	struct bcmstb_intc_softc * const sc = device_private(dev);
	struct bcmstb_intc_ih * const ih = cookie;

	mutex_enter(&sc->sc_lock);
	WR4(sc, sc->sc_regs->mask_set, __BIT(ih->ih_irq));
	atomic_store_relaxed(&sc->sc_handlers[ih->ih_irq], NULL);
	mutex_exit(&sc->sc_lock);

	/* Wait out a handler that may still be running on another CPU.  */
	xc_barrier(0);
	kmem_free(ih, sizeof(*ih));
}

static bool
bcmstb_intc_intrstr(device_t dev, u_int *specifier, char *buf, size_t buflen)
{
	const u_int irq = be32toh(specifier[0]);

	if (irq >= BCMSTB_INTC_NIRQ)
		return false;
	snprintf(buf, buflen, "%s irq %u", device_xname(dev), irq);
	return true;
}

static void
bcmstb_intc_mask(device_t dev, void *cookie)
{
	struct bcmstb_intc_softc * const sc = device_private(dev);
	struct bcmstb_intc_ih * const ih = cookie;

	WR4(sc, sc->sc_regs->mask_set, __BIT(ih->ih_irq));
}

static void
bcmstb_intc_unmask(device_t dev, void *cookie)
{
	struct bcmstb_intc_softc * const sc = device_private(dev);
	struct bcmstb_intc_ih * const ih = cookie;

	WR4(sc, sc->sc_regs->mask_clear, __BIT(ih->ih_irq));
}

static const struct fdtbus_interrupt_controller_func bcmstb_intc_funcs = {
	.establish = bcmstb_intc_establish,
	.disestablish = bcmstb_intc_disestablish,
	.intrstr = bcmstb_intc_intrstr,
	.mask = bcmstb_intc_mask,
	.unmask = bcmstb_intc_unmask,
};

static int
bcmstb_intc_match(device_t parent, cfdata_t cf, void *aux)
{
	struct fdt_attach_args * const faa = aux;

	return of_compatible_match(faa->faa_phandle, compat_data);
}

static void
bcmstb_intc_attach(device_t parent, device_t self, void *aux)
{
	struct bcmstb_intc_softc * const sc = device_private(self);
	struct fdt_attach_args * const faa = aux;
	const int phandle = faa->faa_phandle;
	char intrstr[128];
	bus_addr_t addr;
	bus_size_t size;
	int error;

	sc->sc_dev = self;
	sc->sc_phandle = phandle;
	sc->sc_bst = faa->faa_bst;
	sc->sc_regs = of_compatible_lookup(phandle, compat_data)->data;
	mutex_init(&sc->sc_lock, MUTEX_DEFAULT, IPL_VM);

	if (fdtbus_get_reg(phandle, 0, &addr, &size) != 0 ||
	    bus_space_map(sc->sc_bst, addr, size, 0, &sc->sc_bsh) != 0) {
		aprint_error(": couldn't map registers\n");
		return;
	}

	aprint_naive("\n");
	aprint_normal(": Broadcom L2 interrupt controller (%s)\n",
	    sc->sc_regs->edge ? "edge" : "level");

	/*
	 * Everything masked until a handler is established.  The mask
	 * status then reads back the inputs the controller has (BCM2711's
	 * always-on one has 12), and unmasking input 0 through mask clear
	 * must clear just its bit.  Otherwise the layout is not this
	 * controller's, and its inputs would never arrive or never stop.
	 */
	WR4(sc, sc->sc_regs->mask_set, 0xffffffff);
	const uint32_t all = RD4(sc, sc->sc_regs->mask_status);
	WR4(sc, sc->sc_regs->mask_clear, __BIT(0));
	const uint32_t one = RD4(sc, sc->sc_regs->mask_status);
	WR4(sc, sc->sc_regs->mask_set, __BIT(0));
	if ((all & __BIT(0)) == 0 || one != (all & ~__BIT(0))) {
		aprint_error_dev(self, "mask registers read %#x, %#x after"
		    " masking all and unmasking input 0: not this layout\n",
		    all, one);
		return;
	}
	sc->sc_inputs = all;
	aprint_verbose_dev(self, "%u inputs\n", popcount32(all));
	if (sc->sc_regs->edge)
		WR4(sc, sc->sc_regs->clear, 0xffffffff);

	if (!fdtbus_intr_str(phandle, 0, intrstr, sizeof(intrstr))) {
		aprint_error_dev(self, "couldn't decode interrupt\n");
		return;
	}
	sc->sc_ih = fdtbus_intr_establish_xname(phandle, 0, IPL_VM,
	    FDT_INTR_MPSAFE, bcmstb_intc_intr, sc, device_xname(self));
	if (sc->sc_ih == NULL) {
		aprint_error_dev(self, "couldn't establish interrupt on %s\n",
		    intrstr);
		return;
	}
	aprint_normal_dev(self, "interrupting on %s\n", intrstr);

	error = fdtbus_register_interrupt_controller(self, phandle,
	    &bcmstb_intc_funcs);
	if (error != 0)
		aprint_error_dev(self, "couldn't register with fdtbus: %d\n",
		    error);
}
