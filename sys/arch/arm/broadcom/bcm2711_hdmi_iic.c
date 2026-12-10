/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The i2c controllers behind the BCM2711's HDMI ports
 * ("brcm,bcm2711-hdmi-i2c"), which the HDMI nodes name as their "ddc":
 * the display data channel, on which a monitor's EDID is read (0x50,
 * segment pointer 0x30) and, from HDMI 2.0, its status and control
 * registers are read and written (SCDC, 0x54) -- a sink has to be
 * told there before it is sent a scrambled signal, which every mode
 * above 340 MHz is.
 *
 * The controller runs one transaction at a time out of its registers:
 * the target's address, up to 32 bytes to send, up to 32 bytes
 * received, two counts, the direction, and a register that starts the
 * transaction and reports its end and a missing acknowledgement.  A
 * transaction is a write, a read, or a write followed by a repeated
 * start and a read.  Two bits leave out its start (and address) or its
 * stop, which joins transactions into one longer write; a third makes
 * a transaction that follows one without a stop begin with a repeated
 * start.
 *
 * A write without a stop that a read follows -- the offset before a
 * register is read, or the E-DDC segment before an EDID block -- is
 * not sent when it is asked for but kept, and sent with the read as the controller's write-then-read:
 * a read alone after a write without a stop did not work reliably on
 * the hardware (it ends flagged as not acknowledged).
 *
 * The register layout and the meaning of the bits used here were found
 * on the hardware, with a monitor's EDID as the check: what a field
 * does is noted where it is defined.  Not everything the controller
 * has was looked for:
 * - The bus speed is left as the firmware set it (the device tree asks
 *   for 97.5 kHz); the speed field of the control register is carried
 *   over untouched.
 * - There is no interrupt in the device tree for these controllers;
 *   the end of a transaction is polled for.
 * - A read cannot be continued: the controller does not acknowledge
 *   the last byte it reads, with or without a stop.  A read of more
 *   than 32 bytes is therefore issued as several reads, each with its
 *   own start and stop.  One that follows a one-byte write is taken
 *   for a read at an offset (EDID, SCDC): each part sends the offset
 *   again, moved on, and before it the write that came before the
 *   whole (the E-DDC segment pointer, which a stop resets).  Any other
 *   long read relies on the device going on where it stopped.
 * - The second register block of the node ("auto-i2c") can run
 *   transactions by itself; it is left alone, as the firmware left it.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/bus.h>
#include <sys/device.h>
#include <sys/kernel.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/systm.h>

#include <dev/i2c/i2cvar.h>

#include <dev/fdt/fdtvar.h>

/* Registers, 32 bits each.  */
#define	BSC_CHIP_ADDRESS	0x00	/* target address << 1 */
#define	BSC_DATA_IN(n)		(0x04 + 4 * (n))	/* 8: bytes to send */
#define	BSC_CNT			0x24
#define	 BSC_CNT_FIRST		__BITS(5,0)	/* bytes, first part */
#define	 BSC_CNT_SECOND		__BITS(11,6)	/* bytes read after a write */
#define	BSC_CTL			0x28
#define	 BSC_CTL_DIR		__BITS(1,0)
#define	  BSC_DIR_WRITE		0
#define	  BSC_DIR_READ		1
#define	  BSC_DIR_WRITE_READ	3	/* write, repeated start, read */
#define	BSC_IIC_ENABLE		0x2c
#define	 BSC_IIC_ENABLE_GO	__BIT(0)	/* set to start; clear after */
#define	 BSC_IIC_ENABLE_DONE	__BIT(1)
#define	 BSC_IIC_ENABLE_NOACK	__BIT(2)	/* address or byte not acked */
#define	 BSC_IIC_ENABLE_NOSTOP	__BIT(4)
#define	 BSC_IIC_ENABLE_NOSTART	__BIT(5)	/* no start, no address */
#define	 BSC_IIC_ENABLE_RESTART	__BIT(6)	/* after one with NOSTOP */
#define	BSC_DATA_OUT(n)		(0x30 + 4 * (n))	/* 8: bytes received */
#define	BSC_CTLHI		0x50
#define	 BSC_CTLHI_4BYTE	__BIT(6)	/* 4 bytes a data register */

#define	BSC_MAXBYTES		32

/* Bounds of sc_patience.  */
#define	BSC_PATIENCE_MIN	8
#define	BSC_PATIENCE_MAX	512

struct bcmhdmiiic_softc {
	device_t		sc_dev;
	bus_space_tag_t		sc_bst;
	bus_space_handle_t	sc_bsh;
	struct i2c_controller	sc_i2c;
	u_int			sc_freq;	/* bus speed, Hz */

	/* A write without a stop, kept for the read that follows.  */
	i2c_addr_t		sc_pend_addr;
	size_t			sc_pend_len;	/* 0: none */
	uint8_t			sc_pend[BSC_MAXBYTES];
	bool			sc_held;	/* last one sent had no stop */
	i2c_addr_t		sc_held_addr;	/* and went here */

	/*
	 * How many times a transaction's own length is waited for it:
	 * raised when one runs out, for targets that hold the clock.
	 */
	u_int			sc_patience;
};

#define	BSC_READ(sc, reg)						\
	bus_space_read_4((sc)->sc_bst, (sc)->sc_bsh, (reg))
#define	BSC_WRITE(sc, reg, val)						\
	bus_space_write_4((sc)->sc_bst, (sc)->sc_bsh, (reg), (val))

static int	bcmhdmiiic_match(device_t, cfdata_t, void *);
static void	bcmhdmiiic_attach(device_t, device_t, void *);

CFATTACH_DECL_NEW(bcmhdmiiic, sizeof(struct bcmhdmiiic_softc),
    bcmhdmiiic_match, bcmhdmiiic_attach, NULL, NULL);

static const struct device_compatible_entry compat_data[] = {
	{ .compat = "brcm,bcm2711-hdmi-i2c" },
	DEVICE_COMPAT_EOL
};

/*
 * One transaction: send nw bytes (direction write), or receive nr
 * (read), or both (write, then read).  enable is NOSTOP and NOSTART as
 * wanted.
 */
static int
bcmhdmiiic_xact(struct bcmhdmiiic_softc *sc, i2c_addr_t addr,
    const uint8_t *w, size_t nw, uint8_t *r, size_t nr, uint32_t enable,
    int flags)
{
	const u_int dir = nw == 0 ? BSC_DIR_READ :
	    nr == 0 ? BSC_DIR_WRITE : BSC_DIR_WRITE_READ;
	uint32_t ctl, status, word;
	u_int us, waited;
	size_t i;

	KASSERT(nw <= BSC_MAXBYTES && nr <= BSC_MAXBYTES);
	KASSERT(nw + nr > 0);

	BSC_WRITE(sc, BSC_IIC_ENABLE, 0);
	BSC_WRITE(sc, BSC_CHIP_ADDRESS, addr << 1);
	for (i = 0; i < nw; i += 4) {
		word = 0;
		for (size_t j = 0; j < 4 && i + j < nw; j++)
			word |= (uint32_t)w[i + j] << (8 * j);
		BSC_WRITE(sc, BSC_DATA_IN(i / 4), word);
	}
	/* A read alone has its count in the first field.  */
	BSC_WRITE(sc, BSC_CNT, dir == BSC_DIR_READ ?
	    __SHIFTIN(nr, BSC_CNT_FIRST) :
	    __SHIFTIN(nw, BSC_CNT_FIRST) | __SHIFTIN(nr, BSC_CNT_SECOND));
	ctl = BSC_READ(sc, BSC_CTL);
	BSC_WRITE(sc, BSC_CTL,
	    (ctl & ~BSC_CTL_DIR) | __SHIFTIN(dir, BSC_CTL_DIR));
	BSC_WRITE(sc, BSC_IIC_ENABLE, BSC_IIC_ENABLE_GO | enable);

	/*
	 * Nine clocks a byte, and the address bytes, at the bus's
	 * speed; a target may stretch the clock, so wait for several
	 * times that before giving up.
	 */
	us = (u_int)((nw + nr + 2) * 9 * 1000000ULL / sc->sc_freq);
	for (waited = 0;;) {
		status = BSC_READ(sc, BSC_IIC_ENABLE);
		if (status & BSC_IIC_ENABLE_DONE)
			break;
		if (waited > sc->sc_patience * us) {
			BSC_WRITE(sc, BSC_IIC_ENABLE, 0);
			/* The next one, or the retry, is given longer.  */
			if (sc->sc_patience < BSC_PATIENCE_MAX)
				sc->sc_patience *= 2;
			return ETIMEDOUT;
		}
		/*
		 * Its own length is waited out busily; past that the
		 * target is holding the clock, and the CPU is given up
		 * where it may be.
		 */
		if (waited <= 2 * us || cold || (flags & I2C_F_POLL) != 0) {
			delay(MAX(us / 8, 1));
			waited += MAX(us / 8, 1);
		} else {
			kpause("bcmddc", false, 1, NULL);
			waited += tick;
		}
	}
	BSC_WRITE(sc, BSC_IIC_ENABLE, 0);
	if (status & BSC_IIC_ENABLE_NOACK)
		return EIO;

	for (i = 0; i < nr; i += 4) {
		word = BSC_READ(sc, BSC_DATA_OUT(i / 4));
		for (size_t j = 0; j < 4 && i + j < nr; j++)
			r[i + j] = word >> (8 * j);
	}
	return 0;
}

/* A transaction as bcmhdmiiic_xact, with the bus's state kept up.  */
static int
bcmhdmiiic_step(struct bcmhdmiiic_softc *sc, i2c_addr_t addr,
    const uint8_t *w, size_t nw, uint8_t *r, size_t nr, uint32_t enable,
    int flags)
{
	int error;

	if (sc->sc_held && (enable & BSC_IIC_ENABLE_NOSTART) == 0)
		enable |= BSC_IIC_ENABLE_RESTART;
	error = bcmhdmiiic_xact(sc, addr, w, nw, r, nr, enable, flags);
	sc->sc_held = error == 0 && (enable & BSC_IIC_ENABLE_NOSTOP) != 0;
	sc->sc_held_addr = addr;
	return error;
}

/* Send bytes, 32 at a time, as one write.  */
static int
bcmhdmiiic_write(struct bcmhdmiiic_softc *sc, i2c_addr_t addr,
    const uint8_t *w, size_t nw, bool stop, int flags)
{
	size_t off, n;
	uint32_t enable;
	int error;

	for (off = 0; off < nw; off += n) {
		n = MIN(nw - off, BSC_MAXBYTES);
		enable = off > 0 ? BSC_IIC_ENABLE_NOSTART : 0;
		if (off + n < nw || !stop)
			enable |= BSC_IIC_ENABLE_NOSTOP;
		error = bcmhdmiiic_step(sc, addr, w + off, n, NULL, 0, enable,
		    flags);
		if (error)
			return error;
	}
	return 0;
}

static int
bcmhdmiiic_exec(void *priv, i2c_op_t op, i2c_addr_t addr,
    const void *cmdbuf, size_t cmdlen, void *buf, size_t len, int flags)
{
	struct bcmhdmiiic_softc * const sc = priv;
	const bool rd = I2C_OP_READ_P(op);
	const uint8_t *cmd = cmdbuf, *w;
	uint8_t wbuf[BSC_MAXBYTES], pfx[BSC_MAXBYTES], *data = buf;
	i2c_addr_t pfx_addr = 0;
	size_t nw, n, off, npfx = 0;
	int error;

	/*
	 * A kept write that this is not the read for goes out now,
	 * without its stop.  Whether it was acknowledged its caller can
	 * no longer be told (the segment pointer of a monitor without
	 * one is such a write, and is not).
	 */
	if (sc->sc_pend_len != 0 &&
	    !(rd && cmdlen == 0 && addr == sc->sc_pend_addr)) {
		(void)bcmhdmiiic_write(sc, sc->sc_pend_addr, sc->sc_pend,
		    sc->sc_pend_len, false, flags);
		/* A read that follows may have to send it again.  */
		memcpy(pfx, sc->sc_pend, sc->sc_pend_len);
		pfx_addr = sc->sc_pend_addr;
		npfx = sc->sc_pend_len;
		sc->sc_pend_len = 0;
	}

	if (!rd) {
		nw = cmdlen + len;
		if (nw == 0)	/* a probe of the address */
			return bcmhdmiiic_step(sc, addr, NULL, 0, wbuf, 1, 0,
			    flags);
		if (nw <= BSC_MAXBYTES) {
			memcpy(wbuf, cmd, cmdlen);
			memcpy(wbuf + cmdlen, data, len);
			if (!I2C_OP_STOP_P(op)) {
				/* Kept for the read that follows.  */
				memcpy(sc->sc_pend, wbuf, nw);
				sc->sc_pend_addr = addr;
				sc->sc_pend_len = nw;
				return 0;
			}
			return bcmhdmiiic_write(sc, addr, wbuf, nw, true,
			    flags);
		}
		/* Long: the command, then the data, as one write.  */
		if (cmdlen > BSC_MAXBYTES)
			return EINVAL;
		if (cmdlen != 0) {
			error = bcmhdmiiic_step(sc, addr, cmd, cmdlen, NULL,
			    0, BSC_IIC_ENABLE_NOSTOP, flags);
			if (error)
				return error;
			/* The rest follows without a start.  */
			for (off = 0; off < len; off += n) {
				uint32_t enable = BSC_IIC_ENABLE_NOSTART;

				n = MIN(len - off, BSC_MAXBYTES);
				if (off + n < len || !I2C_OP_STOP_P(op))
					enable |= BSC_IIC_ENABLE_NOSTOP;
				error = bcmhdmiiic_step(sc, addr, data + off,
				    n, NULL, 0, enable, flags);
				if (error)
					return error;
			}
			return 0;
		}
		return bcmhdmiiic_write(sc, addr, data, len,
		    I2C_OP_STOP_P(op), flags);
	}

	/*
	 * A read.  What is sent before it, the command or the kept
	 * write, goes with its first 32 bytes as a write-then-read.
	 * The rest are transactions of their own (see above): with a
	 * command of one byte, taken for the offset to read at, the
	 * same again with the offset moved on, and before it the write
	 * that preceded the first (the segment pointer, which the stop
	 * in between has reset).
	 */
	if (sc->sc_pend_len != 0) {
		w = sc->sc_pend;
		nw = sc->sc_pend_len;
		sc->sc_pend_len = 0;
	} else {
		w = cmd;
		nw = cmdlen;
	}
	if (nw > BSC_MAXBYTES)
		return EINVAL;
	if (len == 0) {
		if (nw == 0)	/* a probe of the address */
			return bcmhdmiiic_step(sc, addr, NULL, 0, wbuf, 1, 0,
			    flags);
		return bcmhdmiiic_write(sc, addr, w, nw, I2C_OP_STOP_P(op),
		    flags);
	}
	for (off = 0; off < len; off += n) {
		n = MIN(len - off, BSC_MAXBYTES);
		if (off == 0) {
			error = bcmhdmiiic_step(sc, addr, w, nw, data, n, 0,
			    flags);
		} else if (nw == 1 && w[0] + off <= 0xff) {
			if (npfx != 0)
				(void)bcmhdmiiic_write(sc, pfx_addr, pfx,
				    npfx, false, flags);
			wbuf[0] = w[0] + off;
			error = bcmhdmiiic_step(sc, addr, wbuf, 1, data + off,
			    n, 0, flags);
		} else {
			error = bcmhdmiiic_step(sc, addr, NULL, 0, data + off,
			    n, 0, flags);
		}
		if (error)
			return error;
	}
	return 0;
}

/*
 * The bus is given up.  A write still kept, its read never having
 * come, goes out now, with a stop; nothing of one caller's is left
 * for the next.
 */
static void
bcmhdmiiic_release_bus(void *priv, int flags)
{
	struct bcmhdmiiic_softc * const sc = priv;

	if (sc->sc_pend_len != 0) {
		(void)bcmhdmiiic_write(sc, sc->sc_pend_addr, sc->sc_pend,
		    sc->sc_pend_len, true, flags);
		sc->sc_pend_len = 0;
	} else if (sc->sc_held) {
		/* Left without a stop: an empty read ends it.  */
		uint8_t b;

		(void)bcmhdmiiic_step(sc, sc->sc_held_addr, NULL, 0, &b, 1, 0,
		    flags);
	}
	sc->sc_held = false;
}

static int
bcmhdmiiic_match(device_t parent, cfdata_t cf, void *aux)
{
	struct fdt_attach_args * const faa = aux;

	return of_compatible_match(faa->faa_phandle, compat_data);
}

static void
bcmhdmiiic_attach(device_t parent, device_t self, void *aux)
{
	struct bcmhdmiiic_softc * const sc = device_private(self);
	struct fdt_attach_args * const faa = aux;
	const int phandle = faa->faa_phandle;
	bus_addr_t addr;
	bus_size_t size;

	sc->sc_dev = self;
	sc->sc_bst = faa->faa_bst;
	if (fdtbus_get_reg(phandle, 0, &addr, &size) != 0 ||
	    bus_space_map(sc->sc_bst, addr, size, 0, &sc->sc_bsh) != 0) {
		aprint_error(": couldn't map registers\n");
		return;
	}
	if (of_getprop_uint32(phandle, "clock-frequency", &sc->sc_freq) != 0 ||
	    sc->sc_freq == 0)
		sc->sc_freq = 100000;

	aprint_naive("\n");
	aprint_normal(": HDMI DDC\n");

	sc->sc_patience = BSC_PATIENCE_MIN;
	BSC_WRITE(sc, BSC_IIC_ENABLE, 0);
	BSC_WRITE(sc, BSC_CTLHI, BSC_READ(sc, BSC_CTLHI) | BSC_CTLHI_4BYTE);

	iic_tag_init(&sc->sc_i2c);
	sc->sc_i2c.ic_cookie = sc;
	sc->sc_i2c.ic_exec = bcmhdmiiic_exec;
	sc->sc_i2c.ic_release_bus = bcmhdmiiic_release_bus;
	iicbus_attach(self, &sc->sc_i2c);
}
