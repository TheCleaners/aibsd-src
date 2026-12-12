/*	$NetBSD: if_ure.c,v 1.65 2026/11/26 12:35:54 msaitoh Exp $	*/
/*	$OpenBSD: if_ure.c,v 1.39 2026/11/06 09:12:07 kirill Exp $	*/

/*-
 * Copyright (c) 2015, 2016, 2019 Kevin Lo <kevlo@openbsd.org>
 * Copyright (c) 2020 Jonathon Fletcher <jonathon.fletcher@gmail.com>
 * All rights reserved.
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
 * RealTek RTL8152, RTL8153, RTL8153B, RTL8156, RTL8156B and RTL8153D
 * USB Ethernet.
 *
 * The chip code follows OpenBSD's driver; the transfers, the interface
 * and the PHY go through usbnet(9).  The 10/100/1000 chips have a PHY
 * that rgephy(4) drives; the 2.5 Gb/s ones are driven here, their link
 * state read from the MAC once a second.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: if_ure.c,v 1.65 2026/11/26 12:35:54 msaitoh Exp $");

#ifdef _KERNEL_OPT
#include "opt_usb.h"
#include "opt_inet.h"
#endif

#include <sys/param.h>
#include <sys/cprng.h>
#include <sys/atomic.h>
#include <sys/sysctl.h>

#include <net/route.h>

#include <dev/usb/usbnet.h>

#include <netinet/in_offload.h>		/* XXX for in_undefer_cksum() */
#ifdef INET6
#include <netinet/in.h>
#include <netinet6/in6_offload.h>	/* XXX for in6_undefer_cksum() */
#endif

#include <dev/ic/rtl81x9reg.h>		/* XXX for RTK_GMEDIASTAT */
#include <dev/usb/if_urereg.h>
#include <dev/usb/if_urevar.h>

#define URE_PRINTF(sc, fmt, args...) \
	device_printf((sc)->sc_un.un_dev, fmt, ##args)

#define URE_DEBUG
#ifdef URE_DEBUG
#define DPRINTF(x)	do { if (uredebug) printf x; } while (0)
#define DPRINTFN(n, x)	do { if (uredebug >= (n)) printf x; } while (0)
int	uredebug = 0;
#else
#define DPRINTF(x)
#define DPRINTFN(n, x)
#endif

#define ETHER_IS_ZERO(addr) \
	(!(addr[0] | addr[1] | addr[2] | addr[3] | addr[4] | addr[5]))

#define	URE_SC(un)	((struct ure_softc *)(un))
#define	URE_UDEV(sc)	((sc)->sc_un.un_udev)
#define	URE_DYING(sc)	usbnet_isdying(&(sc)->sc_un)

static const struct usb_devno ure_devs[] = {
	{ USB_VENDOR_REALTEK, USB_PRODUCT_REALTEK_RTL8152 },
	{ USB_VENDOR_REALTEK, USB_PRODUCT_REALTEK_RTL8153 },
	{ USB_VENDOR_REALTEK, USB_PRODUCT_REALTEK_RTL8156 },
	{ USB_VENDOR_TPLINK,  USB_PRODUCT_TPLINK_UE300 },
};

static uint32_t	ure_txcsum(struct mbuf *);
static int	ure_rxcsum(struct ifnet *, struct ure_rxpkt *);

static void	ure_rtl8152_init(struct ure_softc *);
static int	ure_rtl8153_init(struct ure_softc *);
static int	ure_rtl8153b_init(struct ure_softc *);
static void	ure_sysctl_attach(struct ure_softc *);
static int	ure_rtl8152_nic_reset(struct ure_softc *);
static int	ure_rtl8153_nic_reset(struct ure_softc *);
static uint16_t	ure_rtl8153_phy_status(struct ure_softc *, int);
static int	ure_wait_for_flash(struct ure_softc *);
static void	ure_reset_bmu(struct ure_softc *);
static void	ure_disable_teredo(struct ure_softc *);
static void	ure_reset(struct ure_softc *);
static void	ure_mac_init(struct ure_softc *);
static void	ure_rxvlan(struct ure_softc *);
static bool	ure_get_link_status(struct ure_softc *);
static int	ure_media_upd(struct ifnet *);
static void	ure_media_sts(struct ifnet *, struct ifmediareq *);

static void	ure_uno_stop(struct ifnet *, int);
static void	ure_uno_mcast(struct ifnet *);
static int	ure_uno_mii_read_reg(struct usbnet *, int, int, uint16_t *);
static int	ure_uno_mii_write_reg(struct usbnet *, int, int, uint16_t);
static void	ure_uno_miibus_statchg(struct ifnet *);
static unsigned ure_uno_tx_prepare(struct usbnet *, struct mbuf *,
				   struct usbnet_chain *);
static void	ure_uno_rx_loop(struct usbnet *, struct usbnet_chain *,
				uint32_t);
static int	ure_uno_init(struct ifnet *);
static void	ure_uno_tick(struct usbnet *);
static int	ure_uno_reset(struct usbnet *);

static int	ure_match(device_t, cfdata_t, void *);
static void	ure_attach(device_t, device_t, void *);
static int	ure_detach(device_t, int);

CFATTACH_DECL_NEW(ure, sizeof(struct ure_softc), ure_match, ure_attach,
    ure_detach, usbnet_activate);

static const struct usbnet_ops ure_ops = {
	.uno_stop = ure_uno_stop,
	.uno_mcast = ure_uno_mcast,
	.uno_read_reg = ure_uno_mii_read_reg,
	.uno_write_reg = ure_uno_mii_write_reg,
	.uno_statchg = ure_uno_miibus_statchg,
	.uno_tx_prepare = ure_uno_tx_prepare,
	.uno_rx_loop = ure_uno_rx_loop,
	.uno_init = ure_uno_init,
	.uno_reset = ure_uno_reset,
	.uno_tick = ure_uno_tick,
};

static int
ure_ctl(struct ure_softc *sc, uint8_t rw, uint16_t val, uint16_t index,
    void *buf, int len)
{
	usb_device_request_t req;
	usbd_status err;

	if (URE_DYING(sc))
		return 0;

	/*
	 * The chip's registers are behind its control endpoint.  Once a
	 * request has gone unanswered or has failed, none is sent until
	 * the device has been reset (ure_uno_reset), which the tick asks
	 * for: a chip in that state is not read register by register, a
	 * timeout each, under locks that others wait for.
	 */
	if (atomic_load_relaxed(&sc->sc_ctlfail)) {
		if (rw == URE_CTL_READ)
			memset(buf, 0, len);
		return -1;
	}

	if (rw == URE_CTL_WRITE)
		req.bmRequestType = UT_WRITE_VENDOR_DEVICE;
	else
		req.bmRequestType = UT_READ_VENDOR_DEVICE;
	req.bRequest = UR_SET_ADDRESS;
	USETW(req.wValue, val);
	USETW(req.wIndex, index);
	USETW(req.wLength, len);

	DPRINTFN(5, ("ure_ctl: rw %d, val %04hu, index %04hu, len %d\n",
	    rw, val, index, len));
	err = usbd_do_request_flags(URE_UDEV(sc), &req, buf, 0, NULL,
	    URE_CTL_TIMEOUT_MS);
	if (err) {
		DPRINTF(("ure_ctl: error %d\n", err));
		atomic_inc_uint(&sc->sc_ctlerrs);
		/*
		 * Not answered, or failed after the host controller's
		 * own tries (which may have given the endpoint up until
		 * the device is reset): the chip's state is not known.
		 */
		if ((err == USBD_TIMEOUT || err == USBD_IOERROR) &&
		    !URE_DYING(sc))
			atomic_store_relaxed(&sc->sc_ctlfail, true);
		if (rw == URE_CTL_READ)
			memset(buf, 0, len);
		return -1;
	}

	return 0;
}

static int
ure_read_mem(struct ure_softc *sc, uint16_t addr, uint16_t index,
    void *buf, int len)
{
	return ure_ctl(sc, URE_CTL_READ, addr, index, buf, len);
}

static int
ure_write_mem(struct ure_softc *sc, uint16_t addr, uint16_t index,
    void *buf, int len)
{
	return ure_ctl(sc, URE_CTL_WRITE, addr, index, buf, len);
}

static uint8_t
ure_read_1(struct ure_softc *sc, uint16_t reg, uint16_t index)
{
	uint32_t val;
	uint8_t temp[4];
	uint8_t shift;

	shift = (reg & 3) << 3;
	reg &= ~3;

	ure_read_mem(sc, reg, index, &temp, 4);
	val = UGETDW(temp);
	val >>= shift;

	return val & 0xff;
}

static uint16_t
ure_read_2(struct ure_softc *sc, uint16_t reg, uint16_t index)
{
	uint32_t val;
	uint8_t temp[4];
	uint8_t shift;

	shift = (reg & 2) << 3;
	reg &= ~3;

	ure_read_mem(sc, reg, index, &temp, 4);
	val = UGETDW(temp);
	val >>= shift;

	return val & 0xffff;
}

static uint32_t
ure_read_4(struct ure_softc *sc, uint16_t reg, uint16_t index)
{
	uint8_t temp[4];

	ure_read_mem(sc, reg, index, &temp, 4);
	return UGETDW(temp);
}

static int
ure_write_1(struct ure_softc *sc, uint16_t reg, uint16_t index, uint32_t val)
{
	uint16_t byen;
	uint8_t temp[4];
	uint8_t shift;

	byen = URE_BYTE_EN_BYTE;
	shift = reg & 3;
	val &= 0xff;

	if (reg & 3) {
		byen <<= shift;
		val <<= (shift << 3);
		reg &= ~3;
	}

	USETDW(temp, val);
	return ure_write_mem(sc, reg, index | byen, &temp, 4);
}

static int
ure_write_2(struct ure_softc *sc, uint16_t reg, uint16_t index, uint32_t val)
{
	uint16_t byen;
	uint8_t temp[4];
	uint8_t shift;

	byen = URE_BYTE_EN_WORD;
	shift = reg & 2;
	val &= 0xffff;

	if (reg & 2) {
		byen <<= shift;
		val <<= (shift << 3);
		reg &= ~3;
	}

	USETDW(temp, val);
	return ure_write_mem(sc, reg, index | byen, &temp, 4);
}

static int
ure_write_4(struct ure_softc *sc, uint16_t reg, uint16_t index, uint32_t val)
{
	uint8_t temp[4];

	USETDW(temp, val);
	return ure_write_mem(sc, reg, index | URE_BYTE_EN_DWORD, &temp, 4);
}

#define URE_SETBIT_1(sc, reg, index, x)					\
	ure_write_1(sc, reg, index, ure_read_1(sc, reg, index) | (x))
#define URE_SETBIT_2(sc, reg, index, x)					\
	ure_write_2(sc, reg, index, ure_read_2(sc, reg, index) | (x))
#define URE_SETBIT_4(sc, reg, index, x)					\
	ure_write_4(sc, reg, index, ure_read_4(sc, reg, index) | (x))

#define URE_CLRBIT_1(sc, reg, index, x)					\
	ure_write_1(sc, reg, index, ure_read_1(sc, reg, index) & ~(x))
#define URE_CLRBIT_2(sc, reg, index, x)					\
	ure_write_2(sc, reg, index, ure_read_2(sc, reg, index) & ~(x))
#define URE_CLRBIT_4(sc, reg, index, x)					\
	ure_write_4(sc, reg, index, ure_read_4(sc, reg, index) & ~(x))

/* The PHY's registers, through the PLA's OCP window. */
static uint16_t
ure_phy_read(struct ure_softc *sc, uint16_t addr)
{
	uint16_t reg;

	ure_write_2(sc, URE_PLA_OCP_GPHY_BASE, URE_MCU_TYPE_PLA, addr & 0xf000);
	reg = (addr & 0x0fff) | 0xb000;

	return ure_read_2(sc, reg, URE_MCU_TYPE_PLA);
}

static void
ure_phy_write(struct ure_softc *sc, uint16_t addr, uint16_t data)
{
	uint16_t reg;

	ure_write_2(sc, URE_PLA_OCP_GPHY_BASE, URE_MCU_TYPE_PLA, addr & 0xf000);
	reg = (addr & 0x0fff) | 0xb000;

	ure_write_2(sc, reg, URE_MCU_TYPE_PLA, data);
}

static int
ure_uno_mii_read_reg(struct usbnet *un, int phy, int reg, uint16_t *val)
{
	struct ure_softc * const sc = URE_SC(un);

	if (un->un_phyno != phy) {
		*val = 0;
		return EINVAL;
	}

	/* Let the rgephy driver read the URE_PLA_PHYSTATUS register. */
	if (reg == RTK_GMEDIASTAT) {
		*val = ure_read_1(sc, URE_PLA_PHYSTATUS, URE_MCU_TYPE_PLA);
		return 0;
	}

	/*
	 * A value that was not read is not passed off as one: zeros
	 * would be taken for a PHY without a link.
	 */
	const unsigned errs = atomic_load_relaxed(&sc->sc_ctlerrs);

	*val = ure_phy_read(sc, URE_OCP_BASE_MII + reg * 2);
	if (atomic_load_relaxed(&sc->sc_ctlerrs) != errs)
		return EIO;

	return 0;
}

static int
ure_uno_mii_write_reg(struct usbnet *un, int phy, int reg, uint16_t val)
{
	struct ure_softc * const sc = URE_SC(un);

	if (un->un_phyno != phy)
		return EINVAL;

	ure_phy_write(sc, URE_OCP_BASE_MII + reg * 2, val);

	return 0;
}

static void
ure_uno_miibus_statchg(struct ifnet *ifp)
{
	struct usbnet * const un = ifp->if_softc;
	struct ure_softc * const sc = URE_SC(un);
	struct mii_data * const mii = usbnet_mii(un);
	bool link = false;

	if (usbnet_isdying(un) || mii == NULL)
		return;

	if ((mii->mii_media_status & (IFM_ACTIVE | IFM_AVALID)) ==
	    (IFM_ACTIVE | IFM_AVALID)) {
		switch (IFM_SUBTYPE(mii->mii_media_active)) {
		case IFM_10_T:
		case IFM_100_TX:
			link = true;
			break;
		case IFM_1000_T:
			if ((sc->sc_flags & URE_FLAG_8152) != 0)
				break;
			link = true;
			break;
		default:
			break;
		}
	}
	if (!link)
		return;

	/*
	 * The first link after a reset: what the MAC accepts and has
	 * enabled as the link finds it, logged with the reset's stages.
	 */
	const bool trace = usbnet_reset_tracing(un);
	if (trace) {
		device_printf(un->un_dev, "link up: media %#x, receive "
		    "configuration %#x, command %#x\n",
		    mii->mii_media_active,
		    ure_read_4(sc, URE_PLA_RCR, URE_MCU_TYPE_PLA),
		    ure_read_1(sc, URE_PLA_CR, URE_MCU_TYPE_PLA));
	}
	usbnet_set_link(un, true);

	/*
	 * A link change resets the MAC's settings (its address, receive
	 * and transmit enables); until they are set again, no frame
	 * passes.
	 */
	if (ifp->if_flags & IFF_RUNNING)
		ure_mac_init(sc);
	if (trace) {
		device_printf(un->un_dev, "link up: after the MAC's setup: "
		    "receive configuration %#x, command %#x\n",
		    ure_read_4(sc, URE_PLA_RCR, URE_MCU_TYPE_PLA),
		    ure_read_1(sc, URE_PLA_CR, URE_MCU_TYPE_PLA));
	}
}

static void
ure_uno_mcast(struct ifnet *ifp)
{
	struct usbnet *un = ifp->if_softc;
	struct ure_softc * const sc = URE_SC(un);
	struct ethercom *ec = usbnet_ec(un);
	struct ether_multi *enm;
	struct ether_multistep step;
	uint32_t hashes[2] = { 0, 0 };
	uint32_t hash, rxmode;
	uint8_t buf[8];

	if (usbnet_isdying(un))
		return;

	rxmode = ure_read_4(sc, URE_PLA_RCR, URE_MCU_TYPE_PLA);
	rxmode &= ~URE_RCR_ACPT_ALL;

	/* Always accept frames to our station address, and broadcast. */
	rxmode |= URE_RCR_APM | URE_RCR_AB | URE_RCR_AM;

	ETHER_LOCK(ec);
	if (usbnet_ispromisc(un)) {
		ec->ec_flags |= ETHER_F_ALLMULTI;
		rxmode |= URE_RCR_AAP;
		hashes[0] = hashes[1] = 0xffffffff;
		goto update;
	}
	ec->ec_flags &= ~ETHER_F_ALLMULTI;
	ETHER_FIRST_MULTI(step, ec, enm);
	while (enm != NULL) {
		if (memcmp(enm->enm_addrlo, enm->enm_addrhi, ETHER_ADDR_LEN)) {
			/* A range: accept all multicast. */
			ec->ec_flags |= ETHER_F_ALLMULTI;
			hashes[0] = hashes[1] = 0xffffffff;
			goto update;
		}
		hash = ether_crc32_be(enm->enm_addrlo, ETHER_ADDR_LEN) >> 26;
		if (hash < 32)
			hashes[0] |= 1U << hash;
		else
			hashes[1] |= 1U << (hash - 32);
		ETHER_NEXT_MULTI(step, enm);
	}
	hash = bswap32(hashes[0]);
	hashes[0] = bswap32(hashes[1]);
	hashes[1] = hash;
update:
	ETHER_UNLOCK(ec);
	USETDW(&buf[0], hashes[0]);
	USETDW(&buf[4], hashes[1]);
	ure_write_mem(sc, URE_PLA_MAR, URE_MCU_TYPE_PLA | URE_BYTE_EN_DWORD,
	    buf, sizeof(buf));
	ure_write_4(sc, URE_PLA_RCR, URE_MCU_TYPE_PLA, rxmode);
}

static void
ure_reset(struct ure_softc *sc)
{
	int i;

	if (sc->sc_flags & URE_FLAG_8156) {
		URE_CLRBIT_1(sc, URE_PLA_CR, URE_MCU_TYPE_PLA, URE_CR_TE);
		URE_CLRBIT_2(sc, URE_USB_BMU_RESET, URE_MCU_TYPE_USB,
		    BMU_RESET_EP_IN);
		URE_SETBIT_2(sc, URE_USB_USB_CTRL, URE_MCU_TYPE_USB,
		    URE_CDC_ECM_EN);
		URE_CLRBIT_1(sc, URE_PLA_CR, URE_MCU_TYPE_PLA, URE_CR_RE);
		URE_SETBIT_2(sc, URE_USB_BMU_RESET, URE_MCU_TYPE_USB,
		    BMU_RESET_EP_IN);
		URE_CLRBIT_2(sc, URE_USB_USB_CTRL, URE_MCU_TYPE_USB,
		    URE_CDC_ECM_EN);
		return;
	}

	ure_write_1(sc, URE_PLA_CR, URE_MCU_TYPE_PLA, URE_CR_RST);

	for (i = 0; i < URE_TIMEOUT; i++) {
		if (URE_DYING(sc) || atomic_load_relaxed(&sc->sc_ctlfail))
			return;
		if (!(ure_read_1(sc, URE_PLA_CR, URE_MCU_TYPE_PLA) &
		    URE_CR_RST))
			break;
		delay(100);
	}
	if (i == URE_TIMEOUT)
		URE_PRINTF(sc, "reset never completed\n");
}

/*
 * Set the MAC address, the receive aggregation and early-receive sizes,
 * and enable receive and transmit: at init, and again after each link
 * change.
 */
static void
ure_mac_init(struct ure_softc *sc)
{
	struct ifnet * const ifp = usbnet_ifp(&sc->sc_un);
	uint8_t eaddr[8];
	uint32_t reg;

	memset(eaddr, 0, sizeof(eaddr));
	memcpy(eaddr, CLLADDR(ifp->if_sadl), ETHER_ADDR_LEN);
	ure_write_1(sc, URE_PLA_CRWECR, URE_MCU_TYPE_PLA, URE_CRWECR_CONFIG);
	ure_write_mem(sc, URE_PLA_IDR, URE_MCU_TYPE_PLA | URE_BYTE_EN_SIX_BYTES,
	    eaddr, 8);
	ure_write_1(sc, URE_PLA_CRWECR, URE_MCU_TYPE_PLA, URE_CRWECR_NORAML);

	if (!(sc->sc_flags & URE_FLAG_8152)) {
		if (sc->sc_flags & URE_FLAG_8156B)
			URE_CLRBIT_2(sc, URE_USB_RX_AGGR_NUM, URE_MCU_TYPE_USB,
			    URE_RX_AGGR_NUM_MASK);

		reg = sc->sc_rxbufsz - URE_FRAMELEN(ifp->if_mtu) -
		    sizeof(struct ure_rxpkt) - URE_RX_BUF_ALIGN;

		if (sc->sc_flags &
		    (URE_FLAG_8153B | URE_FLAG_8156 | URE_FLAG_8156B)) {
			ure_write_2(sc, URE_USB_RX_EARLY_SIZE, URE_MCU_TYPE_USB,
			    reg / URE_RX_BUF_ALIGN);
			ure_write_2(sc, URE_USB_RX_EARLY_AGG, URE_MCU_TYPE_USB,
			    (sc->sc_flags & URE_FLAG_8153B) ? 158 : 80);
			ure_write_2(sc, URE_USB_PM_CTRL_STATUS,
			    URE_MCU_TYPE_USB, 1875);

			if (URE_UDEV(sc)->ud_speed == USB_SPEED_HIGH) {
				reg = ure_read_2(sc, URE_USB_L1_CTRL,
				    URE_MCU_TYPE_USB);
				reg &= ~0x0f;
				ure_write_2(sc, URE_USB_L1_CTRL,
				    URE_MCU_TYPE_USB, reg | 0x01);
			}
		} else {
			ure_write_2(sc, URE_USB_RX_EARLY_SIZE, URE_MCU_TYPE_USB,
			    reg / 4);
			switch (URE_UDEV(sc)->ud_speed) {
			case USB_SPEED_SUPER:
				reg = URE_COALESCE_SUPER / 8;
				break;
			case USB_SPEED_HIGH:
				reg = URE_COALESCE_HIGH / 8;
				break;
			default:
				reg = URE_COALESCE_SLOW / 8;
				break;
			}
			ure_write_2(sc, URE_USB_RX_EARLY_AGG, URE_MCU_TYPE_USB,
			    reg);
		}

		if (sc->sc_chip & URE_CHIP_VER_7420) {
			URE_SETBIT_2(sc, URE_PLA_MAC_PWR_CTRL4,
			    URE_MCU_TYPE_PLA, URE_IDLE_SPDWN_EN);
		}

		if ((sc->sc_chip & URE_CHIP_VER_6010) ||
		    (sc->sc_flags & URE_FLAG_8156B)) {
			URE_CLRBIT_2(sc, URE_USB_FW_TASK, URE_MCU_TYPE_USB,
			    URE_FC_PATCH_TASK);
			usbd_delay_ms(URE_UDEV(sc), 1);
			URE_SETBIT_2(sc, URE_USB_FW_TASK, URE_MCU_TYPE_USB,
			    URE_FC_PATCH_TASK);
		}
	}

	/* Reset the packet filter. */
	URE_CLRBIT_2(sc, URE_PLA_FMC, URE_MCU_TYPE_PLA, URE_FMC_FCR_MCU_EN);
	URE_SETBIT_2(sc, URE_PLA_FMC, URE_MCU_TYPE_PLA, URE_FMC_FCR_MCU_EN);

	/* Enable transmit and receive. */
	URE_SETBIT_1(sc, URE_PLA_CR, URE_MCU_TYPE_PLA, URE_CR_RE | URE_CR_TE);

	if (sc->sc_flags & (URE_FLAG_8153B | URE_FLAG_8156 | URE_FLAG_8156B)) {
		ure_write_1(sc, URE_USB_UPT_RXDMA_OWN, URE_MCU_TYPE_USB,
		    URE_OWN_UPDATE | URE_OWN_CLEAR);
	}

	URE_CLRBIT_2(sc, URE_PLA_MISC_1, URE_MCU_TYPE_PLA, URE_RXDY_GATED_EN);
}

/*
 * EEE on the RTL8153 family: the MAC's low-power idle in both
 * directions, and the 100 and 1000 Mb/s abilities the PHY advertises
 * (the link partner learns of a change at the next negotiation).
 */
static void
ure_eee_set(struct ure_softc *sc, bool on)
{

	if (on) {
		URE_SETBIT_2(sc, URE_PLA_EEE_CR, URE_MCU_TYPE_PLA,
		    URE_EEE_RX_EN | URE_EEE_TX_EN);
		ure_phy_write(sc, URE_OCP_EEE_ADV,
		    URE_EEE_100TX | URE_EEE_1000T);
	} else {
		URE_CLRBIT_2(sc, URE_PLA_EEE_CR, URE_MCU_TYPE_PLA,
		    URE_EEE_RX_EN | URE_EEE_TX_EN);
		ure_phy_write(sc, URE_OCP_EEE_ADV, 0);
	}
}

/*
 * The power saving hw.ureN.* leaves on or switches off, after the chip
 * setup has made its own choices.  The RTL8153 family only: the
 * RTL8152 is a USB 2 device, and its ALDPS is set differently.
 */
static void
ure_power_policy(struct ure_softc *sc)
{
	static uint8_t u1u2_off[8];

	if (sc->sc_flags & URE_FLAG_8152)
		return;
	if (!sc->sc_pm_lpm && URE_UDEV(sc)->ud_speed == USB_SPEED_SUPER) {
		if (sc->sc_flags &
		    (URE_FLAG_8153B | URE_FLAG_8156 | URE_FLAG_8156B))
			URE_CLRBIT_2(sc, URE_USB_LPM_CONFIG,
			    URE_MCU_TYPE_USB, LPM_U1U2_EN);
		else
			ure_write_mem(sc, URE_USB_TOLERANCE,
			    URE_BYTE_EN_SIX_BYTES, u1u2_off,
			    sizeof(u1u2_off));
	}
	if (!sc->sc_pm_aldps)
		ure_phy_write(sc, URE_OCP_POWER_CFG,
		    ure_phy_read(sc, URE_OCP_POWER_CFG) & ~URE_EN_ALDPS);
	if (sc->sc_pm_eee >= 0)
		ure_eee_set(sc, sc->sc_pm_eee != 0);
}

/*
 * The chip's setup from power-on or a USB reset, which each init
 * (ure_uno_init) builds on and does not repeat: the wait for the
 * chip's own start, the PHY switched on, power cut and its wake-ups
 * off, the link-change polling.  At attach, and after the device was
 * reset (usbnet_reset).
 */
static int
ure_chip_init(struct ure_softc *sc)
{

	switch (sc->sc_flags & URE_FLAG_CHIP_MASK) {
	case URE_FLAG_8152:
		ure_rtl8152_init(sc);
		return 0;
	case URE_FLAG_8153B:
	case URE_FLAG_8156:
	case URE_FLAG_8156B:
		return ure_rtl8153b_init(sc);
	default:
		return ure_rtl8153_init(sc);
	}
}

static int
ure_uno_reset(struct usbnet *un)
{
	struct ure_softc * const sc = URE_SC(un);
	int error;

	/* The device was reset: its control endpoint is asked again. */
	atomic_store_relaxed(&sc->sc_ctlfail, false);
	sc->sc_ctlfail_told = false;

	error = ure_chip_init(sc);
	/*
	 * Still not answered, right after its reset: not asked for
	 * again and again.  The error has the device attached anew.
	 */
	if (error == 0 && atomic_load_relaxed(&sc->sc_ctlfail))
		error = EIO;
	return error;
}

static int
ure_uno_init(struct ifnet *ifp)
{
	struct usbnet * const un = ifp->if_softc;
	struct ure_softc * const sc = URE_SC(un);
	int error;
	int tries;

	/*
	 * The chip stopped answering its control requests while the
	 * interface was down (ure_ctl), or does so now: nothing but a
	 * reset of the device makes it answer, and nobody else asks for
	 * one for an interface that is down -- the tick does not run.
	 * Once before, if it is known already, and once after a first
	 * try that ran into it.
	 */
	for (tries = 0;; tries++) {
		if (atomic_load_relaxed(&sc->sc_ctlfail)) {
			error = usbnet_reset_stopped(un,
			    "a control request failed with the interface "
			    "down");
			if (error)
				return error;
		}
		if (sc->sc_flags & URE_FLAG_8152)
			error = ure_rtl8152_nic_reset(sc);
		else
			error = ure_rtl8153_nic_reset(sc);
		if (error == 0)
			break;
		if (!atomic_load_relaxed(&sc->sc_ctlfail) || tries == 1)
			return error;
	}

	ure_mac_init(sc);
	ure_power_policy(sc);

	if (URE_NOMII(sc)) {
		/*
		 * Start from link down, told to the stack too, so the
		 * first carrier the tick sees is reported (usbnet starts
		 * a device without MII with its link up).
		 */
		mutex_enter(&sc->sc_medialock);
		sc->sc_link = false;
		error = ure_media_upd(ifp);
		mutex_exit(&sc->sc_medialock);
		usbnet_link_update(un, false);
	}
	return error;
}

static void
ure_uno_stop(struct ifnet *ifp, int disable __unused)
{
	struct usbnet * const un = ifp->if_softc;
	struct ure_softc * const sc = URE_SC(un);

	ure_reset(sc);
	if (URE_NOMII(sc)) {
		mutex_enter(&sc->sc_medialock);
		sc->sc_link = false;
		mutex_exit(&sc->sc_medialock);
		usbnet_link_update(un, false);
	}
}

/*
 * The 2.5 Gb/s chips: their link state, from the MAC, once a second.
 */
static void
ure_uno_tick(struct usbnet *un)
{
	struct ure_softc * const sc = URE_SC(un);
	bool link;

	/*
	 * A control request went unanswered or failed (ure_ctl): the
	 * chip cannot be read or set until it is reset.  Asked for once.
	 */
	if (atomic_load_relaxed(&sc->sc_ctlfail) && !sc->sc_ctlfail_told) {
		sc->sc_ctlfail_told = true;
		usbnet_reset(un, "a control request failed");
	}

	if (!URE_NOMII(sc) || usbnet_isdying(un))
		return;

	mutex_enter(&sc->sc_medialock);
	link = ure_get_link_status(sc);
	if (link) {
		/* Enable transmit and receive. */
		URE_SETBIT_1(sc, URE_PLA_CR, URE_MCU_TYPE_PLA,
		    URE_CR_RE | URE_CR_TE);
	}
	if (link == sc->sc_link) {
		mutex_exit(&sc->sc_medialock);
		return;
	}
	sc->sc_link = link;
	mutex_exit(&sc->sc_medialock);
	usbnet_link_update(un, link);
}

static bool
ure_get_link_status(struct ure_softc *sc)
{

	return (ure_read_2(sc, URE_PLA_PHYSTATUS, URE_MCU_TYPE_PLA) &
	    URE_PHYSTATUS_LINK) != 0;
}

static int
ure_media_upd(struct ifnet *ifp)
{
	struct usbnet * const un = ifp->if_softc;
	struct ure_softc * const sc = URE_SC(un);
	struct ifmedia * const ifm = &sc->sc_ifmedia;
	int anar, gig, reg = 0, i;

	KASSERT(mutex_owned(&sc->sc_medialock));

	if (usbnet_isdying(un))
		return EIO;
	if (IFM_TYPE(ifm->ifm_media) != IFM_ETHER)
		return EINVAL;

	if (!(sc->sc_chip & URE_CHIP_VER_7420)) {
		reg = ure_phy_read(sc, URE_OCP_10GBT_CTRL);
		if (reg == 0xffff)
			return EINVAL;
		reg &= ~URE_ADV_2500TFDX;
	}

	anar = ANAR_TX_FD | ANAR_TX | ANAR_10_FD | ANAR_10;
	gig = GTCR_ADV_1000TFDX | GTCR_ADV_1000THDX;

	switch (IFM_SUBTYPE(ifm->ifm_media)) {
	case IFM_AUTO:
		if (!(sc->sc_chip & URE_CHIP_VER_7420))
			reg |= URE_ADV_2500TFDX;
		break;
	case IFM_2500_T:
		reg |= URE_ADV_2500TFDX;
		ifp->if_baudrate = IF_Mbps(2500);
		break;
	case IFM_1000_T:
		ifp->if_baudrate = IF_Gbps(1);
		break;
	case IFM_100_TX:
		anar &= ~(ANAR_10_FD | ANAR_10);
		gig = 0;
		ifp->if_baudrate = IF_Mbps(100);
		break;
	case IFM_10_T:
		anar &= ~(ANAR_TX_FD | ANAR_TX);
		gig = 0;
		ifp->if_baudrate = IF_Mbps(10);
		break;
	default:
		URE_PRINTF(sc, "unsupported media type\n");
		return EINVAL;
	}

	ure_phy_write(sc, URE_OCP_BASE_MII + MII_ANAR * 2,
	    anar | ANAR_PAUSE_ASYM | ANAR_FC);
	ure_phy_write(sc, URE_OCP_BASE_MII + MII_100T2CR * 2, gig);
	if (!(sc->sc_chip & URE_CHIP_VER_7420))
		ure_phy_write(sc, URE_OCP_10GBT_CTRL, reg);
	reg = BMCR_AUTOEN | BMCR_STARTNEG;
	if (sc->sc_flags & URE_FLAG_PHY_RESET)
		reg |= BMCR_RESET;
	ure_phy_write(sc, URE_OCP_BASE_MII + MII_BMCR, reg);
	if (sc->sc_flags & URE_FLAG_PHY_RESET) {
		sc->sc_flags &= ~URE_FLAG_PHY_RESET;
		for (i = 0; i < URE_PHY_TIMEOUT; i++) {
			if (atomic_load_relaxed(&sc->sc_ctlfail))
				break;
			usbd_delay_ms(URE_UDEV(sc), 1);
			if (!(ure_phy_read(sc,
			    URE_OCP_BASE_MII + MII_BMCR) & BMCR_RESET))
				break;
		}
		if (i == URE_PHY_TIMEOUT)
			URE_PRINTF(sc, "PHY reset timed out\n");
	}

	return 0;
}

static void
ure_media_sts(struct ifnet *ifp, struct ifmediareq *ifmr)
{
	struct usbnet * const un = ifp->if_softc;
	struct ure_softc * const sc = URE_SC(un);
	uint16_t status;

	KASSERT(mutex_owned(&sc->sc_medialock));

	ifmr->ifm_active = IFM_ETHER;
	ifmr->ifm_status = IFM_AVALID;
	if ((ifp->if_flags & IFF_RUNNING) == 0 || usbnet_isdying(un)) {
		ifmr->ifm_active |= IFM_NONE;
		ifmr->ifm_status = 0;
		return;
	}
	if (!ure_get_link_status(sc))
		return;

	ifmr->ifm_status |= IFM_ACTIVE;
	status = ure_read_2(sc, URE_PLA_PHYSTATUS, URE_MCU_TYPE_PLA);
	if ((status & URE_PHYSTATUS_FDX) || (status & URE_PHYSTATUS_2500MBPS))
		ifmr->ifm_active |= IFM_FDX;
	else
		ifmr->ifm_active |= IFM_HDX;
	if (status & URE_PHYSTATUS_10MBPS)
		ifmr->ifm_active |= IFM_10_T;
	else if (status & URE_PHYSTATUS_100MBPS)
		ifmr->ifm_active |= IFM_100_TX;
	else if (status & URE_PHYSTATUS_1000MBPS)
		ifmr->ifm_active |= IFM_1000_T;
	else if (status & URE_PHYSTATUS_2500MBPS)
		ifmr->ifm_active |= IFM_2500_T;
}

static void
ure_add_media_types(struct ure_softc *sc)
{
	struct ifmedia * const ifm = &sc->sc_ifmedia;

	ifmedia_add(ifm, IFM_ETHER | IFM_10_T, 0, NULL);
	ifmedia_add(ifm, IFM_ETHER | IFM_10_T | IFM_FDX, 0, NULL);
	ifmedia_add(ifm, IFM_ETHER | IFM_100_TX, 0, NULL);
	ifmedia_add(ifm, IFM_ETHER | IFM_100_TX | IFM_FDX, 0, NULL);
	ifmedia_add(ifm, IFM_ETHER | IFM_1000_T, 0, NULL);
	ifmedia_add(ifm, IFM_ETHER | IFM_1000_T | IFM_FDX, 0, NULL);
	if (!(sc->sc_chip & URE_CHIP_VER_7420)) {
		ifmedia_add(ifm, IFM_ETHER | IFM_2500_T, 0, NULL);
		ifmedia_add(ifm, IFM_ETHER | IFM_2500_T | IFM_FDX, 0, NULL);
	}
	ifmedia_add(ifm, IFM_ETHER | IFM_AUTO, 0, NULL);
	ifmedia_set(ifm, IFM_ETHER | IFM_AUTO);
}

static void
ure_rxvlan(struct ure_softc *sc)
{
	uint16_t reg;

	/* Hardware VLAN tagging is not used: leave tags in the frame. */
	if (URE_NOMII(sc)) {
		reg = ure_read_2(sc, URE_PLA_RCR1, URE_MCU_TYPE_PLA);
		reg &= ~(URE_INNER_VLAN | URE_OUTER_VLAN);
		ure_write_2(sc, URE_PLA_RCR1, URE_MCU_TYPE_PLA, reg);
	} else {
		reg = ure_read_2(sc, URE_PLA_CPCR, URE_MCU_TYPE_PLA);
		reg &= ~URE_CPCR_RX_VLAN;
		ure_write_2(sc, URE_PLA_CPCR, URE_MCU_TYPE_PLA, reg);
	}
}

static void
ure_rtl8152_init(struct ure_softc *sc)
{
	uint32_t pwrctrl;

	/* Disable ALDPS. */
	ure_phy_write(sc, URE_OCP_ALDPS_CONFIG, URE_ENPDNPS | URE_LINKENA |
	    URE_DIS_SDSAVE);
	usbd_delay_ms(URE_UDEV(sc), 20);

	if (sc->sc_chip & URE_CHIP_VER_4C00)
		URE_CLRBIT_2(sc, URE_PLA_LED_FEATURE, URE_MCU_TYPE_PLA,
		    URE_LED_MODE_MASK);

	URE_CLRBIT_2(sc, URE_USB_UPS_CTRL, URE_MCU_TYPE_USB, URE_POWER_CUT);
	URE_CLRBIT_2(sc, URE_USB_PM_CTRL_STATUS, URE_MCU_TYPE_USB,
	    URE_RESUME_INDICATE);

	URE_SETBIT_2(sc, URE_PLA_PHY_PWR, URE_MCU_TYPE_PLA,
	    URE_TX_10M_IDLE_EN | URE_PFM_PWM_SWITCH);
	pwrctrl = ure_read_4(sc, URE_PLA_MAC_PWR_CTRL, URE_MCU_TYPE_PLA);
	pwrctrl &= ~URE_MCU_CLK_RATIO_MASK;
	pwrctrl |= URE_MCU_CLK_RATIO | URE_D3_CLK_GATED_EN;
	ure_write_4(sc, URE_PLA_MAC_PWR_CTRL, URE_MCU_TYPE_PLA, pwrctrl);
	ure_write_2(sc, URE_PLA_GPHY_INTR_IMR, URE_MCU_TYPE_PLA,
	    URE_GPHY_STS_MSK | URE_SPEED_DOWN_MSK | URE_SPDWN_RXDV_MSK |
	    URE_SPDWN_LINKCHG_MSK);

	URE_SETBIT_2(sc, URE_PLA_RSTTALLY, URE_MCU_TYPE_PLA, URE_TALLY_RESET);

	/* Enable Rx aggregation. */
	URE_CLRBIT_2(sc, URE_USB_USB_CTRL, URE_MCU_TYPE_USB,
	    URE_RX_AGG_DISABLE | URE_RX_ZERO_EN);
}

static int
ure_wait_autoload(struct ure_softc *sc)
{
	int i;

	for (i = 0; i < 500; i++) {
		if (URE_DYING(sc))
			return ENXIO;
		if (ure_read_2(sc, URE_PLA_BOOT_CTRL, URE_MCU_TYPE_PLA) &
		    URE_AUTOLOAD_DONE)
			return 0;
		usbd_delay_ms(URE_UDEV(sc), 20);
	}
	URE_PRINTF(sc, "timeout waiting for chip autoload\n");
	return ETIMEDOUT;
}

static int
ure_rtl8153_init(struct ure_softc *sc)
{
	uint16_t reg;
	uint8_t u1u2[8];
	int error;

	memset(u1u2, 0x00, sizeof(u1u2));
	ure_write_mem(sc, URE_USB_TOLERANCE, URE_BYTE_EN_SIX_BYTES, u1u2,
	    sizeof(u1u2));

	if ((error = ure_wait_autoload(sc)) != 0)
		return error;

	ure_rtl8153_phy_status(sc, 0);

	if (sc->sc_chip & (URE_CHIP_VER_5C00 | URE_CHIP_VER_5C10 |
	    URE_CHIP_VER_5C20)) {
		ure_phy_write(sc, URE_OCP_ADC_CFG,
		    URE_CKADSEL_L | URE_ADC_EN | URE_EN_EMI_L);
	}

	ure_rtl8153_phy_status(sc, URE_PHY_STAT_LAN_ON);

	URE_CLRBIT_2(sc, URE_USB_U2P3_CTRL, URE_MCU_TYPE_USB, URE_U2P3_ENABLE);

	if (sc->sc_chip & URE_CHIP_VER_5C10) {
		reg = ure_read_2(sc, URE_USB_SSPHYLINK2, URE_MCU_TYPE_USB);
		reg &= ~URE_PWD_DN_SCALE_MASK;
		reg |= URE_PWD_DN_SCALE(96);
		ure_write_2(sc, URE_USB_SSPHYLINK2, URE_MCU_TYPE_USB, reg);

		URE_SETBIT_1(sc, URE_USB_USB2PHY, URE_MCU_TYPE_USB,
		    URE_USB2PHY_L1 | URE_USB2PHY_SUSPEND);
	} else if (sc->sc_chip & URE_CHIP_VER_5C20) {
		URE_CLRBIT_1(sc, URE_PLA_DMY_REG0, URE_MCU_TYPE_PLA,
		    URE_ECM_ALDPS);
	}
	if (sc->sc_chip & (URE_CHIP_VER_5C20 | URE_CHIP_VER_5C30)) {
		if (ure_read_2(sc, URE_USB_BURST_SIZE, URE_MCU_TYPE_USB))
			URE_SETBIT_1(sc, URE_USB_CSR_DUMMY1, URE_MCU_TYPE_USB,
			    URE_DYNAMIC_BURST);
		else
			URE_CLRBIT_1(sc, URE_USB_CSR_DUMMY1, URE_MCU_TYPE_USB,
			    URE_DYNAMIC_BURST);
	}

	URE_SETBIT_1(sc, URE_USB_CSR_DUMMY2, URE_MCU_TYPE_USB, URE_EP4_FULL_FC);

	URE_CLRBIT_2(sc, URE_USB_WDT11_CTRL, URE_MCU_TYPE_USB, URE_TIMER11_EN);

	URE_CLRBIT_2(sc, URE_PLA_LED_FEATURE, URE_MCU_TYPE_PLA,
	    URE_LED_MODE_MASK);

	if ((sc->sc_chip & URE_CHIP_VER_5C10) &&
	    URE_UDEV(sc)->ud_speed != USB_SPEED_SUPER)
		reg = URE_LPM_TIMER_500MS;
	else
		reg = URE_LPM_TIMER_500US;
	ure_write_1(sc, URE_USB_LPM_CTRL, URE_MCU_TYPE_USB,
	    URE_FIFO_EMPTY_1FB | URE_ROK_EXIT_LPM | reg);

	reg = ure_read_2(sc, URE_USB_AFE_CTRL2, URE_MCU_TYPE_USB);
	reg &= ~URE_SEN_VAL_MASK;
	reg |= URE_SEN_VAL_NORMAL | URE_SEL_RXIDLE;
	ure_write_2(sc, URE_USB_AFE_CTRL2, URE_MCU_TYPE_USB, reg);

	ure_write_2(sc, URE_USB_CONNECT_TIMER, URE_MCU_TYPE_USB, 0x0001);

	URE_CLRBIT_2(sc, URE_USB_POWER_CUT, URE_MCU_TYPE_USB,
	    URE_PWR_EN | URE_PHASE2_EN);
	URE_CLRBIT_2(sc, URE_USB_MISC_0, URE_MCU_TYPE_USB, URE_PCUT_STATUS);

	memset(u1u2, 0xff, sizeof(u1u2));
	ure_write_mem(sc, URE_USB_TOLERANCE, URE_BYTE_EN_SIX_BYTES, u1u2,
	    sizeof(u1u2));

	ure_write_2(sc, URE_PLA_MAC_PWR_CTRL, URE_MCU_TYPE_PLA, 0);
	ure_write_2(sc, URE_PLA_MAC_PWR_CTRL2, URE_MCU_TYPE_PLA, 0);
	ure_write_2(sc, URE_PLA_MAC_PWR_CTRL3, URE_MCU_TYPE_PLA, 0);
	ure_write_2(sc, URE_PLA_MAC_PWR_CTRL4, URE_MCU_TYPE_PLA, 0);

	/* Enable Rx aggregation. */
	URE_CLRBIT_2(sc, URE_USB_USB_CTRL, URE_MCU_TYPE_USB,
	    URE_RX_AGG_DISABLE | URE_RX_ZERO_EN);

	URE_SETBIT_2(sc, URE_PLA_RSTTALLY, URE_MCU_TYPE_PLA, URE_TALLY_RESET);

	return 0;
}

static int
ure_rtl8153b_init(struct ure_softc *sc)
{
	uint16_t reg;
	int error;

	if (sc->sc_flags & (URE_FLAG_8156 | URE_FLAG_8156B)) {
		URE_CLRBIT_1(sc, URE_USB_ECM_OP, URE_MCU_TYPE_USB,
		    URE_EN_ALL_SPEED);
		ure_write_2(sc, URE_USB_SPEED_OPTION, URE_MCU_TYPE_USB, 0);
		URE_SETBIT_2(sc, URE_USB_ECM_OPTION, URE_MCU_TYPE_USB,
		    URE_BYPASS_MAC_RESET);

		if (sc->sc_flags & URE_FLAG_8156B)
			URE_SETBIT_2(sc, URE_USB_U2P3_CTRL, URE_MCU_TYPE_USB,
			    URE_RX_DETECT8);
	}

	URE_CLRBIT_2(sc, URE_USB_LPM_CONFIG, URE_MCU_TYPE_USB, LPM_U1U2_EN);

	if (sc->sc_flags & URE_FLAG_8156B) {
		if ((error = ure_wait_for_flash(sc)) != 0)
			return error;
	}

	if ((error = ure_wait_autoload(sc)) != 0)
		return error;

	ure_rtl8153_phy_status(sc, 0);
	ure_rtl8153_phy_status(sc, URE_PHY_STAT_LAN_ON);

	URE_CLRBIT_2(sc, URE_USB_U2P3_CTRL, URE_MCU_TYPE_USB, URE_U2P3_ENABLE);

	/* MSC timer, 32760 ms. */
	ure_write_2(sc, URE_USB_MSC_TIMER, URE_MCU_TYPE_USB, 4095);

	if (!(sc->sc_flags & URE_FLAG_8153B)) {
		/* U1/U2/L1 idle timer, 500 us. */
		ure_write_2(sc, URE_USB_U1U2_TIMER, URE_MCU_TYPE_USB, 500);
	}

	URE_CLRBIT_2(sc, URE_USB_POWER_CUT, URE_MCU_TYPE_USB, URE_PWR_EN);
	URE_CLRBIT_2(sc, URE_USB_MISC_0, URE_MCU_TYPE_USB, URE_PCUT_STATUS);

	URE_CLRBIT_1(sc, URE_USB_POWER_CUT, URE_MCU_TYPE_USB,
	    URE_UPS_EN | URE_USP_PREWAKE);
	URE_CLRBIT_1(sc, URE_USB_MISC_2, URE_MCU_TYPE_USB,
	    URE_UPS_FORCE_PWR_DOWN | URE_UPS_NO_UPS);

	URE_CLRBIT_1(sc, URE_PLA_INDICATE_FALG, URE_MCU_TYPE_PLA,
	    URE_UPCOMING_RUNTIME_D3);
	URE_CLRBIT_1(sc, URE_PLA_SUSPEND_FLAG, URE_MCU_TYPE_PLA,
	    URE_LINK_CHG_EVENT);
	URE_CLRBIT_2(sc, URE_PLA_EXTRA_STATUS, URE_MCU_TYPE_PLA,
	    URE_LINK_CHANGE_FLAG);

	ure_write_1(sc, URE_PLA_CRWECR, URE_MCU_TYPE_PLA, URE_CRWECR_CONFIG);
	URE_CLRBIT_2(sc, URE_PLA_CONFIG34, URE_MCU_TYPE_PLA,
	    URE_LINK_OFF_WAKE_EN);
	ure_write_1(sc, URE_PLA_CRWECR, URE_MCU_TYPE_PLA, URE_CRWECR_NORAML);

	if (sc->sc_flags & URE_FLAG_8153B) {
		reg = ure_read_2(sc, URE_PLA_EXTRA_STATUS, URE_MCU_TYPE_PLA);
		if (ure_read_2(sc, URE_PLA_PHYSTATUS, URE_MCU_TYPE_PLA) &
		    URE_PHYSTATUS_LINK)
			reg |= URE_CUR_LINK_OK;
		else
			reg &= ~URE_CUR_LINK_OK;
		ure_write_2(sc, URE_PLA_EXTRA_STATUS, URE_MCU_TYPE_PLA,
		    reg | URE_POLL_LINK_CHG);
	}

	if (URE_UDEV(sc)->ud_speed == USB_SPEED_SUPER) {
		URE_SETBIT_2(sc, URE_USB_LPM_CONFIG, URE_MCU_TYPE_USB,
		    LPM_U1U2_EN);
	}

	if (sc->sc_flags & URE_FLAG_8156B) {
		URE_CLRBIT_2(sc, URE_PLA_RCR, URE_MCU_TYPE_PLA, URE_SLOT_EN);
		URE_SETBIT_2(sc, URE_PLA_CPCR, URE_MCU_TYPE_PLA,
		    URE_FLOW_CTRL_EN);

		/* Enable fc timer and set timer to 600 ms. */
		ure_write_2(sc, URE_USB_FC_TIMER, URE_MCU_TYPE_USB,
		    URE_CTRL_TIMER_EN | 75);

		reg = ure_read_2(sc, URE_USB_FW_CTRL, URE_MCU_TYPE_USB);
		if (!(ure_read_2(sc, URE_PLA_POL_GPIO_CTRL, URE_MCU_TYPE_PLA) &
		    URE_DACK_DET_EN))
			reg |= URE_FLOW_CTRL_PATCH_2;
		reg &= ~URE_AUTO_SPEEDUP;
		ure_write_2(sc, URE_USB_FW_CTRL, URE_MCU_TYPE_USB, reg);

		URE_SETBIT_2(sc, URE_USB_FW_TASK, URE_MCU_TYPE_USB,
		    URE_FC_PATCH_TASK);
	}

	if (sc->sc_flags & (URE_FLAG_8156 | URE_FLAG_8156B)) {
		/* MAC clock speed down. */
		URE_CLRBIT_2(sc, URE_PLA_MAC_PWR_CTRL3, URE_MCU_TYPE_PLA,
		    URE_PLA_MCU_SPDWN_EN);

		reg = ure_read_2(sc, URE_PLA_EXTRA_STATUS, URE_MCU_TYPE_PLA);
		reg &= ~URE_CUR_LINK_OK;
		if (ure_read_2(sc, URE_PLA_PHYSTATUS, URE_MCU_TYPE_PLA) &
		    URE_PHYSTATUS_LINK)
			reg |= URE_CUR_LINK_OK;
		ure_write_2(sc, URE_PLA_EXTRA_STATUS, URE_MCU_TYPE_PLA,
		    reg | URE_POLL_LINK_CHG);
	} else
		URE_SETBIT_2(sc, URE_PLA_MAC_PWR_CTRL2, URE_MCU_TYPE_PLA,
		    URE_MAC_CLK_SPDWN_EN);

	/* Enable Rx aggregation. */
	URE_CLRBIT_2(sc, URE_USB_USB_CTRL, URE_MCU_TYPE_USB,
	    URE_RX_AGG_DISABLE | URE_RX_ZERO_EN);

	if (sc->sc_flags & URE_FLAG_8156)
		URE_SETBIT_1(sc, URE_USB_BMU_CONFIG, URE_MCU_TYPE_USB,
		    URE_ACT_ODMA);

	if (!(sc->sc_flags & URE_FLAG_8153B)) {
		/*
		 * Select force mode through 0xa5b4 bit 15
		 * 0: MDIO force mode
		 * 1: MMD force mode
		 */
		ure_phy_write(sc, 0xa5b4,
		    ure_phy_read(sc, 0xa5b4) & ~0x8000);
	}

	URE_SETBIT_2(sc, URE_PLA_RSTTALLY, URE_MCU_TYPE_PLA, URE_TALLY_RESET);

	return 0;
}

static int
ure_wait_oob(struct ure_softc *sc)
{
	int i;

	for (i = 0; i < URE_TIMEOUT; i++) {
		if (URE_DYING(sc))
			return ENXIO;
		if (atomic_load_relaxed(&sc->sc_ctlfail))
			return EIO;
		if (ure_read_1(sc, URE_PLA_OOB_CTRL, URE_MCU_TYPE_PLA) &
		    URE_LINK_LIST_READY)
			return 0;
		usbd_delay_ms(URE_UDEV(sc), 1);
	}
	URE_PRINTF(sc, "timeout waiting for OOB control\n");
	return ETIMEDOUT;
}

static int
ure_rtl8152_nic_reset(struct ure_softc *sc)
{
	uint32_t rx_fifo1, rx_fifo2;
	int error;

	/* Disable ALDPS. */
	ure_phy_write(sc, URE_OCP_ALDPS_CONFIG, URE_ENPDNPS | URE_LINKENA |
	    URE_DIS_SDSAVE);
	usbd_delay_ms(URE_UDEV(sc), 20);

	URE_CLRBIT_4(sc, URE_PLA_RCR, URE_MCU_TYPE_PLA, URE_RCR_ACPT_ALL);

	URE_SETBIT_2(sc, URE_PLA_MISC_1, URE_MCU_TYPE_PLA, URE_RXDY_GATED_EN);
	ure_disable_teredo(sc);
	ure_write_1(sc, URE_PLA_CRWECR, URE_MCU_TYPE_PLA, URE_CRWECR_NORAML);
	ure_write_1(sc, URE_PLA_CR, URE_MCU_TYPE_PLA, 0);

	URE_CLRBIT_1(sc, URE_PLA_OOB_CTRL, URE_MCU_TYPE_PLA, URE_NOW_IS_OOB);
	URE_CLRBIT_2(sc, URE_PLA_SFF_STS_7, URE_MCU_TYPE_PLA, URE_MCU_BORW_EN);
	if ((error = ure_wait_oob(sc)) != 0)
		return error;
	URE_SETBIT_2(sc, URE_PLA_SFF_STS_7, URE_MCU_TYPE_PLA, URE_RE_INIT_LL);
	if ((error = ure_wait_oob(sc)) != 0)
		return error;

	ure_reset(sc);

	/* Configure Rx FIFO threshold. */
	ure_write_4(sc, URE_PLA_RXFIFO_CTRL0, URE_MCU_TYPE_PLA,
	    URE_RXFIFO_THR1_NORMAL);
	if (URE_UDEV(sc)->ud_speed == USB_SPEED_FULL) {
		rx_fifo1 = URE_RXFIFO_THR2_FULL;
		rx_fifo2 = URE_RXFIFO_THR3_FULL;
	} else {
		rx_fifo1 = URE_RXFIFO_THR2_HIGH;
		rx_fifo2 = URE_RXFIFO_THR3_HIGH;
	}
	ure_write_4(sc, URE_PLA_RXFIFO_CTRL1, URE_MCU_TYPE_PLA, rx_fifo1);
	ure_write_4(sc, URE_PLA_RXFIFO_CTRL2, URE_MCU_TYPE_PLA, rx_fifo2);

	/* Configure Tx FIFO threshold. */
	ure_write_4(sc, URE_PLA_TXFIFO_CTRL, URE_MCU_TYPE_PLA,
	    URE_TXFIFO_THR_NORMAL);

	ure_write_1(sc, URE_USB_TX_AGG, URE_MCU_TYPE_USB,
	    URE_TX_AGG_MAX_THRESHOLD);
	ure_write_4(sc, URE_USB_RX_BUF_TH, URE_MCU_TYPE_USB, URE_RX_THR_HIGH);
	ure_write_4(sc, URE_USB_TX_DMA, URE_MCU_TYPE_USB,
	    URE_TEST_MODE_DISABLE | URE_TX_SIZE_ADJUST1);

	ure_rxvlan(sc);
	ure_write_2(sc, URE_PLA_RMS, URE_MCU_TYPE_PLA,
	    ETHER_MAX_LEN + ETHER_VLAN_ENCAP_LEN);
	URE_SETBIT_2(sc, URE_PLA_TCR0, URE_MCU_TYPE_PLA, URE_TCR0_AUTO_FIFO);

	/* Enable ALDPS. */
	ure_phy_write(sc, URE_OCP_ALDPS_CONFIG,
	    URE_ENPWRSAVE | URE_ENPDNPS | URE_LINKENA | URE_DIS_SDSAVE);

	return 0;
}

static int
ure_rtl8153_nic_reset(struct ure_softc *sc)
{
	struct ifnet * const ifp = usbnet_ifp(&sc->sc_un);
	uint32_t reg = 0;
	uint8_t u1u2[8] = { 0 };
	int i, error;

	if (sc->sc_flags & (URE_FLAG_8153B | URE_FLAG_8156 | URE_FLAG_8156B)) {
		URE_CLRBIT_2(sc, URE_USB_LPM_CONFIG, URE_MCU_TYPE_USB,
		    LPM_U1U2_EN);
	} else {
		ure_write_mem(sc, URE_USB_TOLERANCE, URE_BYTE_EN_SIX_BYTES,
		    u1u2, sizeof(u1u2));
	}
	URE_CLRBIT_2(sc, URE_USB_U2P3_CTRL, URE_MCU_TYPE_USB, URE_U2P3_ENABLE);

	/* Disable ALDPS. */
	ure_phy_write(sc, URE_OCP_POWER_CFG,
	    ure_phy_read(sc, URE_OCP_POWER_CFG) & ~URE_EN_ALDPS);
	for (i = 0; i < 20; i++) {
		usbd_delay_ms(URE_UDEV(sc), 1);
		if (ure_read_2(sc, 0xe000, URE_MCU_TYPE_PLA) & 0x0100)
			break;
	}

	URE_SETBIT_2(sc, URE_PLA_MISC_1, URE_MCU_TYPE_PLA, URE_RXDY_GATED_EN);
	ure_disable_teredo(sc);

	URE_CLRBIT_4(sc, URE_PLA_RCR, URE_MCU_TYPE_PLA, URE_RCR_ACPT_ALL);

	ure_reset(sc);
	ure_reset_bmu(sc);

	URE_CLRBIT_1(sc, URE_PLA_OOB_CTRL, URE_MCU_TYPE_PLA, URE_NOW_IS_OOB);
	URE_CLRBIT_2(sc, URE_PLA_SFF_STS_7, URE_MCU_TYPE_PLA, URE_MCU_BORW_EN);

	if (!URE_NOMII(sc)) {
		if ((error = ure_wait_oob(sc)) != 0)
			return error;
		URE_SETBIT_2(sc, URE_PLA_SFF_STS_7, URE_MCU_TYPE_PLA,
		    URE_RE_INIT_LL);
		if ((error = ure_wait_oob(sc)) != 0)
			return error;
	}

	ure_rxvlan(sc);

	ure_write_2(sc, URE_PLA_RMS, URE_MCU_TYPE_PLA,
	    URE_FRAMELEN(ifp->if_mtu));
	ure_write_1(sc, URE_PLA_MTPS, URE_MCU_TYPE_PLA, MTPS_JUMBO);

	if (URE_NOMII(sc)) {
		ure_write_2(sc, URE_PLA_RX_FIFO_FULL, URE_MCU_TYPE_PLA,
		    (sc->sc_flags & URE_FLAG_8156) ? 1024 : 512);
		ure_write_2(sc, URE_PLA_RX_FIFO_EMPTY, URE_MCU_TYPE_PLA,
		    (sc->sc_flags & URE_FLAG_8156) ? 2048 : 1024);

		/* Tx share fifo free credit full threshold. */
		ure_write_2(sc, URE_PLA_TXFIFO_CTRL, URE_MCU_TYPE_PLA, 8);
		ure_write_2(sc, URE_PLA_TXFIFO_FULL, URE_MCU_TYPE_PLA, 128);

		if (sc->sc_flags & URE_FLAG_8156)
			URE_SETBIT_2(sc, URE_USB_BMU_CONFIG, URE_MCU_TYPE_USB,
			    URE_ACT_ODMA);

		/* FIFO settings */
		reg = ure_read_2(sc, URE_PLA_RXFIFO_FULL, URE_MCU_TYPE_PLA);
		reg &= ~URE_RXFIFO_FULL_MASK;
		ure_write_2(sc, URE_PLA_RXFIFO_FULL, URE_MCU_TYPE_PLA,
		    reg | 0x0008);

		URE_CLRBIT_2(sc, URE_PLA_MAC_PWR_CTRL3, URE_MCU_TYPE_PLA,
		    URE_PLA_MCU_SPDWN_EN);

		URE_CLRBIT_2(sc, URE_USB_SPEED_OPTION, URE_MCU_TYPE_USB,
		    URE_RG_PWRDN_EN | URE_ALL_SPEED_OFF);

		ure_write_4(sc, URE_USB_RX_BUF_TH, URE_MCU_TYPE_USB,
		    0x00600400);
	} else {
		URE_SETBIT_2(sc, URE_PLA_TCR0, URE_MCU_TYPE_PLA,
		    URE_TCR0_AUTO_FIFO);
		ure_reset(sc);

		/* Configure Rx FIFO threshold. */
		ure_write_4(sc, URE_PLA_RXFIFO_CTRL0, URE_MCU_TYPE_PLA,
		    URE_RXFIFO_THR1_NORMAL);
		ure_write_2(sc, URE_PLA_RXFIFO_CTRL1, URE_MCU_TYPE_PLA,
		    URE_RXFIFO_THR2_NORMAL);
		ure_write_2(sc, URE_PLA_RXFIFO_CTRL2, URE_MCU_TYPE_PLA,
		    URE_RXFIFO_THR3_NORMAL);

		/* Configure Tx FIFO threshold. */
		ure_write_4(sc, URE_PLA_TXFIFO_CTRL, URE_MCU_TYPE_PLA,
		    URE_TXFIFO_THR_NORMAL2);

		if (sc->sc_flags & URE_FLAG_8153B) {
			ure_write_4(sc, URE_USB_RX_BUF_TH, URE_MCU_TYPE_USB,
			    URE_RX_THR_B);

			URE_CLRBIT_2(sc, URE_PLA_MAC_PWR_CTRL3,
			    URE_MCU_TYPE_PLA, URE_PLA_MCU_SPDWN_EN);
		} else {
			URE_SETBIT_1(sc, URE_PLA_CONFIG6, URE_MCU_TYPE_PLA,
			    URE_LANWAKE_CLR_EN);
			URE_CLRBIT_1(sc, URE_PLA_LWAKE_CTRL_REG,
			    URE_MCU_TYPE_PLA, URE_LANWAKE_PIN);
			URE_CLRBIT_2(sc, URE_USB_SSPHYLINK1, URE_MCU_TYPE_USB,
			    URE_DELAY_PHY_PWR_CHG);
		}
	}

	/* Enable ALDPS. */
	ure_phy_write(sc, URE_OCP_POWER_CFG,
	    ure_phy_read(sc, URE_OCP_POWER_CFG) | URE_EN_ALDPS);

	if ((sc->sc_chip & (URE_CHIP_VER_5C20 | URE_CHIP_VER_5C30)) ||
	    URE_NOMII(sc))
		URE_SETBIT_2(sc, URE_USB_U2P3_CTRL, URE_MCU_TYPE_USB,
		    URE_U2P3_ENABLE);

	if (sc->sc_flags & (URE_FLAG_8153B | URE_FLAG_8156 | URE_FLAG_8156B)) {
		if (URE_UDEV(sc)->ud_speed == USB_SPEED_SUPER)
			URE_SETBIT_2(sc, URE_USB_LPM_CONFIG, URE_MCU_TYPE_USB,
			    LPM_U1U2_EN);
	} else {
		memset(u1u2, 0xff, sizeof(u1u2));
		ure_write_mem(sc, URE_USB_TOLERANCE, URE_BYTE_EN_SIX_BYTES,
		    u1u2, sizeof(u1u2));
	}

	return 0;
}

static uint16_t
ure_rtl8153_phy_status(struct ure_softc *sc, int desired)
{
	uint16_t reg = 0;
	int i;

	for (i = 0; i < 500; i++) {
		if (URE_DYING(sc))
			return reg;
		reg = ure_phy_read(sc, URE_OCP_PHY_STATUS) &
		    URE_PHY_STAT_MASK;
		if (desired) {
			if (reg == desired)
				break;
		} else {
			if (reg == URE_PHY_STAT_LAN_ON ||
			    reg == URE_PHY_STAT_PWRDN ||
			    reg == URE_PHY_STAT_EXT_INIT)
				break;
		}
		usbd_delay_ms(URE_UDEV(sc), 20);
	}
	if (i == 500)
		URE_PRINTF(sc, "timeout waiting for phy to stabilize\n");

	return reg;
}

static int
ure_wait_for_flash(struct ure_softc *sc)
{
	int i;

	if ((ure_read_2(sc, URE_PLA_GPHY_CTRL, URE_MCU_TYPE_PLA) &
	    URE_GPHY_FLASH) &&
	    !(ure_read_2(sc, URE_USB_GPHY_CTRL, URE_MCU_TYPE_USB) &
	    URE_BYPASS_FLASH)) {
		for (i = 0; i < 100; i++) {
			if (ure_read_2(sc, URE_USB_GPHY_CTRL,
			    URE_MCU_TYPE_USB) & URE_GPHY_PATCH_DONE)
				break;
			usbd_delay_ms(URE_UDEV(sc), 1);
		}
		if (i == 100) {
			URE_PRINTF(sc, "timeout waiting for loading flash\n");
			return ETIMEDOUT;
		}
	}

	return 0;
}

static void
ure_reset_bmu(struct ure_softc *sc)
{
	uint8_t reg;

	reg = ure_read_1(sc, URE_USB_BMU_RESET, URE_MCU_TYPE_USB);
	reg &= ~(BMU_RESET_EP_IN | BMU_RESET_EP_OUT);
	ure_write_1(sc, URE_USB_BMU_RESET, URE_MCU_TYPE_USB, reg);
	reg |= BMU_RESET_EP_IN | BMU_RESET_EP_OUT;
	ure_write_1(sc, URE_USB_BMU_RESET, URE_MCU_TYPE_USB, reg);
}

static void
ure_disable_teredo(struct ure_softc *sc)
{

	if (sc->sc_flags & (URE_FLAG_8153B | URE_FLAG_8156 | URE_FLAG_8156B))
		ure_write_1(sc, URE_PLA_TEREDO_CFG, URE_MCU_TYPE_PLA, 0xff);
	else {
		URE_CLRBIT_2(sc, URE_PLA_TEREDO_CFG, URE_MCU_TYPE_PLA,
		    URE_TEREDO_SEL | URE_TEREDO_RS_EVENT_MASK |
		    URE_OOB_TEREDO_EN);
	}
	ure_write_2(sc, URE_PLA_WDT6_CTRL, URE_MCU_TYPE_PLA, URE_WDT6_SET_MODE);
	ure_write_2(sc, URE_PLA_REALWOW_TIMER, URE_MCU_TYPE_PLA, 0);
	ure_write_4(sc, URE_PLA_TEREDO_TIMER, URE_MCU_TYPE_PLA, 0);
}

static int
ure_match(device_t parent, cfdata_t match, void *aux)
{
	struct usb_attach_arg *uaa = aux;

	return usb_lookup(ure_devs, uaa->uaa_vendor, uaa->uaa_product) != NULL ?
	    UMATCH_VENDOR_PRODUCT : UMATCH_NONE;
}

static void
ure_attach(device_t parent, device_t self, void *aux)
{
	USBNET_MII_DECL_DEFAULT(unm);
	struct ure_softc * const sc = device_private(self);
	struct usbnet * const un = &sc->sc_un;
	struct usb_attach_arg *uaa = aux;
	struct usbd_device *dev = uaa->uaa_device;
	usb_interface_descriptor_t *id;
	usb_endpoint_descriptor_t *ed;
	const char *chip = NULL;
	int error, i;
	uint16_t ver;
	uint8_t eaddr[8]; /* 2byte padded */
	char *devinfop;
	uint32_t maclo, machi;

	mutex_init(&sc->sc_medialock, MUTEX_DEFAULT, IPL_NONE);

	aprint_naive("\n");
	aprint_normal("\n");
	devinfop = usbd_devinfo_alloc(dev, 0);
	aprint_normal_dev(self, "%s\n", devinfop);
	usbd_devinfo_free(devinfop);

	un->un_dev = self;
	un->un_udev = dev;
	un->un_sc = sc;
	un->un_ops = &ure_ops;
	un->un_rx_xfer_flags = USBD_SHORT_XFER_OK;
	un->un_tx_xfer_flags = USBD_FORCE_SHORT_XFER;
	un->un_rx_list_cnt = URE_RX_LIST_CNT;
	un->un_tx_list_cnt = URE_TX_LIST_CNT;
	/*
	 * usbnet_attach wants sizes; the chip's own are known once its
	 * version is read, and set before the transfers are created at
	 * the interface's first init.
	 */
	un->un_rx_bufsz = URE_8153_RX_BUFSZ;
	un->un_tx_bufsz = URE_TX_BUFSZ;

#define URE_CONFIG_NO	1 /* XXX */
	error = usbd_set_config_no(dev, URE_CONFIG_NO, 1);
	if (error) {
		aprint_error_dev(self, "failed to set configuration: %s\n",
		    usbd_errstr(error));
		return; /* XXX */
	}

	error = usbd_device2interface_handle(dev, URE_IFACE_IDX, &un->un_iface);
	if (error) {
		aprint_error_dev(self, "failed to get interface handle: %s\n",
		    usbd_errstr(error));
		return; /* XXX */
	}

	id = usbd_get_interface_descriptor(un->un_iface);
	for (i = 0; i < id->bNumEndpoints; i++) {
		ed = usbd_interface2endpoint_descriptor(un->un_iface, i);
		if (ed == NULL) {
			aprint_error_dev(self, "couldn't get ep %d\n", i);
			return; /* XXX */
		}
		if (UE_GET_DIR(ed->bEndpointAddress) == UE_DIR_IN &&
		    UE_GET_XFERTYPE(ed->bmAttributes) == UE_BULK) {
			un->un_ed[USBNET_ENDPT_RX] = ed->bEndpointAddress;
		} else if (UE_GET_DIR(ed->bEndpointAddress) == UE_DIR_OUT &&
		    UE_GET_XFERTYPE(ed->bmAttributes) == UE_BULK) {
			un->un_ed[USBNET_ENDPT_TX] = ed->bEndpointAddress;
		}
	}

	/* Set these up now for ure_ctl().  */
	usbnet_attach(un);
	ure_sysctl_attach(sc);

	un->un_phyno = 0;
	sc->sc_txbufsz = URE_TX_BUFSZ;
	sc->sc_rxbufsz = URE_8153_RX_BUFSZ;

	ver = ure_read_2(sc, URE_PLA_TCR1, URE_MCU_TYPE_PLA) & URE_VERSION_MASK;
	switch (ver) {
	case 0x4c00:
		sc->sc_flags = URE_FLAG_8152;
		sc->sc_chip = URE_CHIP_VER_4C00;
		chip = "RTL8152";
		break;
	case 0x4c10:
		sc->sc_flags = URE_FLAG_8152;
		sc->sc_chip = URE_CHIP_VER_4C10;
		chip = "RTL8152";
		break;
	case 0x5c00:
		sc->sc_chip = URE_CHIP_VER_5C00;
		chip = "RTL8153";
		break;
	case 0x5c10:
		sc->sc_chip = URE_CHIP_VER_5C10;
		chip = "RTL8153";
		break;
	case 0x5c20:
		sc->sc_chip = URE_CHIP_VER_5C20;
		chip = "RTL8153";
		break;
	case 0x5c30:
		sc->sc_chip = URE_CHIP_VER_5C30;
		chip = "RTL8153";
		break;
	case 0x6000:
		sc->sc_flags = URE_FLAG_8153B;
		chip = "RTL8153B";
		break;
	case 0x6010:
		sc->sc_flags = URE_FLAG_8153B;
		sc->sc_chip = URE_CHIP_VER_6010;
		chip = "RTL8153B";
		break;
	case 0x7020:
	case 0x7030:
		sc->sc_flags = URE_FLAG_8156;
		sc->sc_txbufsz = URE_8156_TX_BUFSZ;
		chip = "RTL8156";
		break;
	case 0x7410:
		sc->sc_flags = URE_FLAG_8156B;
		sc->sc_txbufsz = URE_8156_TX_BUFSZ;
		chip = "RTL8156B";
		break;
	case 0x7420:
		sc->sc_flags = URE_FLAG_8156B;
		sc->sc_chip = URE_CHIP_VER_7420;
		chip = "RTL8153D";
		break;
	case 0x1030:	/* RTL8157 */
	case 0x2020:	/* RTL8159 */
	default:
		break;
	}
	if (chip == NULL) {
		aprint_error_dev(self, "chip version %04x not supported\n",
		    ver);
		return;
	}
	aprint_normal_dev(self, "%s (ver %04x)\n", chip, ver);

	if (sc->sc_flags & URE_FLAG_8152)
		sc->sc_rxbufsz = URE_8152_RX_BUFSZ;
	un->un_rx_bufsz = sc->sc_rxbufsz;
	un->un_tx_bufsz = sc->sc_txbufsz;

	error = ure_chip_init(sc);
	if (error)
		return;

	if (sc->sc_chip & URE_CHIP_VER_4C00)
		ure_read_mem(sc, URE_PLA_IDR, URE_MCU_TYPE_PLA, eaddr,
		    sizeof(eaddr));
	else
		ure_read_mem(sc, URE_PLA_BACKUP, URE_MCU_TYPE_PLA, eaddr,
		    sizeof(eaddr));
	/*
	 * Some chips don't provide a viable MAC address, e.g., what's present
	 * on the NanoPi R1 and R2S.
	 */
	/*
	 * Not one whose requests went unanswered, though: what was read
	 * is nothing then, the chip is not set up, and an interface
	 * with an address made up here would stand for another machine.
	 */
	if (atomic_load_relaxed(&sc->sc_ctlfail)) {
		aprint_error_dev(self, "a control request failed during "
		    "attach: no interface\n");
		return;
	}
	if (ETHER_IS_ZERO(eaddr)) {
		maclo = 0x00f0 | ETHER_MACADDR_UL |
		    (cprng_strong32() & 0xffff0000);
		machi = cprng_strong32() & 0xffff;
		eaddr[0] = maclo & 0xff;
		eaddr[1] = (maclo >> 8) & 0xff;
		eaddr[2] = (maclo >> 16) & 0xff;
		eaddr[3] = (maclo >> 24) & 0xff;
		eaddr[4] = machi & 0xff;
		eaddr[5] = (machi >> 8) & 0xff;
	}
	memcpy(un->un_eaddr, eaddr, sizeof(un->un_eaddr));

	struct ifnet *ifp = usbnet_ifp(un);

	/*
	 * We don't support TSOv4 and v6 for now, that are required to
	 * be handled in software for some cases.
	 */
	ifp->if_capabilities = IFCAP_CSUM_IPv4_Tx |
	    IFCAP_CSUM_TCPv4_Tx | IFCAP_CSUM_UDPv4_Tx |
	    IFCAP_CSUM_TCPv6_Tx | IFCAP_CSUM_UDPv6_Tx;

	if (!(sc->sc_chip & URE_CHIP_VER_4C00))
		ifp->if_capabilities |= IFCAP_CSUM_IPv4_Rx |
		    IFCAP_CSUM_TCPv4_Rx | IFCAP_CSUM_UDPv4_Rx |
		    IFCAP_CSUM_TCPv6_Rx | IFCAP_CSUM_UDPv6_Rx;
	struct ethercom *ec = usbnet_ec(un);
	ec->ec_capabilities = ETHERCAP_VLAN_MTU;
#ifdef notyet
	ec->ec_capabilities |= ETHERCAP_JUMBO_MTU;
#endif

	if (URE_NOMII(sc)) {
		/* The PHY is not one mii(4) drives: media are ours. */
		ifmedia_init_with_lock(&sc->sc_ifmedia, 0, ure_media_upd,
		    ure_media_sts, &sc->sc_medialock);
		ure_add_media_types(sc);
		ec->ec_ifmedia = &sc->sc_ifmedia;
		usbnet_attach_ifp(un, IFF_SIMPLEX | IFF_BROADCAST |
		    IFF_MULTICAST, 0, NULL);
		return;
	}

	if (!(sc->sc_flags & URE_FLAG_8152))
		unm.un_mii_flags = MIIF_DOPAUSE;

	unm.un_mii_phyloc = un->un_phyno;
	usbnet_attach_ifp(un, IFF_SIMPLEX | IFF_BROADCAST | IFF_MULTICAST,
	    0, &unm);
}

static int
ure_sysctl_pm(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	/* eee also takes -1: as the chip comes up.  */
	const int lo = strcmp(rnode->sysctl_name, "eee") == 0 ? -1 : 0;
	int v, error;

	v = *(int *)rnode->sysctl_data;
	node.sysctl_data = &v;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	if (v < lo || v > 1)
		return EINVAL;
	*(int *)rnode->sysctl_data = v;
	return 0;
}

/*
 * hw.ureN.reset: writing 1 has the device reset (usbnet_reset), as the
 * usbnet stall watchdog does.
 */
static int
ure_sysctl_reset(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct ure_softc * const sc = rnode->sysctl_data;
	int v = 0, error;

	node.sysctl_data = &v;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	if (v != 1)
		return EINVAL;
	usbnet_reset(&sc->sc_un, "asked for by sysctl");
	return 0;
}

/* hw.ureN.lpm, .aldps, .eee: taken at the next init (ifconfig up).  */
static void
ure_sysctl_attach(struct ure_softc *sc)
{
	const struct sysctlnode *rnode;
	device_t dev = sc->sc_un.un_dev;

	sc->sc_pm_lpm = 1;
	sc->sc_pm_aldps = 1;
	sc->sc_pm_eee = -1;
	if (sysctl_createv(&sc->sc_sysctllog, 0, NULL, &rnode, 0,
	    CTLTYPE_NODE, device_xname(dev),
	    SYSCTL_DESCR("ure(4) power saving, from the next init"),
	    NULL, 0, NULL, 0, CTL_HW, CTL_CREATE, CTL_EOL) != 0)
		return;
	(void)sysctl_createv(&sc->sc_sysctllog, 0, &rnode, NULL,
	    CTLFLAG_READWRITE, CTLTYPE_INT, "lpm",
	    SYSCTL_DESCR("USB U1/U2 link power management (SuperSpeed)"),
	    ure_sysctl_pm, 0, &sc->sc_pm_lpm, 0, CTL_CREATE, CTL_EOL);
	(void)sysctl_createv(&sc->sc_sysctllog, 0, &rnode, NULL,
	    CTLFLAG_READWRITE, CTLTYPE_INT, "aldps",
	    SYSCTL_DESCR("PHY power down while the link is down (ALDPS)"),
	    ure_sysctl_pm, 0, &sc->sc_pm_aldps, 0, CTL_CREATE, CTL_EOL);
	(void)sysctl_createv(&sc->sc_sysctllog, 0, &rnode, NULL,
	    CTLFLAG_READWRITE, CTLTYPE_INT, "eee",
	    SYSCTL_DESCR("Energy-efficient Ethernet: 1 on, 0 off, "
		"-1 as the chip comes up"),
	    ure_sysctl_pm, 0, &sc->sc_pm_eee, 0, CTL_CREATE, CTL_EOL);
	(void)sysctl_createv(&sc->sc_sysctllog, 0, &rnode, NULL,
	    CTLFLAG_READWRITE, CTLTYPE_INT, "reset",
	    SYSCTL_DESCR("Write 1: reset the device, as the stall "
		"watchdog does"),
	    ure_sysctl_reset, 0, (void *)sc, 0, CTL_CREATE, CTL_EOL);
}

static int
ure_detach(device_t self, int flags)
{
	struct ure_softc * const sc = device_private(self);
	int error;

	/*
	 * The sysctl nodes first: their handlers use the usbnet softc,
	 * which usbnet_detach frees, and sysctl_teardown waits for any
	 * still running.
	 */
	sysctl_teardown(&sc->sc_sysctllog);
	error = usbnet_detach(self, flags);
	if (error)
		return error;
	if (sc->sc_ifmedia.ifm_lock != NULL)
		ifmedia_fini(&sc->sc_ifmedia);
	mutex_destroy(&sc->sc_medialock);
	return 0;
}

static void
ure_uno_rx_loop(struct usbnet *un, struct usbnet_chain *c, uint32_t total_len)
{
	struct ifnet *ifp = usbnet_ifp(un);
	uint8_t *buf = c->unc_buf;
	uint16_t pkt_len = 0;
	uint16_t pkt_count = 0;
	struct ure_rxpkt rxhdr;

	do {
		if (total_len < sizeof(rxhdr)) {
			DPRINTF(("too few bytes left for a packet header\n"));
			if_statinc(ifp, if_ierrors);
			return;
		}

		buf += roundup(pkt_len, 8);

		memcpy(&rxhdr, buf, sizeof(rxhdr));
		total_len -= sizeof(rxhdr);

		pkt_len = le32toh(rxhdr.ure_pktlen) & URE_RXPKT_LEN_MASK;
		DPRINTFN(4, ("next packet is %d bytes\n", pkt_len));
		if (pkt_len > total_len || pkt_len < ETHER_CRC_LEN) {
			DPRINTF(("bad packet length %d\n", pkt_len));
			if_statinc(ifp, if_ierrors);
			return;
		}

		total_len -= roundup(pkt_len, 8);
		buf += sizeof(rxhdr);

		usbnet_enqueue(un, buf, pkt_len - ETHER_CRC_LEN,
			       ure_rxcsum(ifp, &rxhdr), 0, 0);

		pkt_count++;
		
	} while (total_len > 0);

	if (pkt_count)
		rnd_add_uint32(usbnet_rndsrc(un), pkt_count);
}

static int
ure_rxcsum(struct ifnet *ifp, struct ure_rxpkt *rp)
{
	int enabled = ifp->if_csum_flags_rx, flags = 0;
	uint32_t csum, misc;

	if (enabled == 0)
		return 0;

	csum = le32toh(rp->ure_csum);
	misc = le32toh(rp->ure_misc);

	if (csum & URE_RXPKT_IPV4_CS) {
		flags |= M_CSUM_IPv4;
		if (csum & URE_RXPKT_TCP_CS)
			flags |= M_CSUM_TCPv4;
		if (csum & URE_RXPKT_UDP_CS)
			flags |= M_CSUM_UDPv4;
	} else if (csum & URE_RXPKT_IPV6_CS) {
		flags = 0;
		if (csum & URE_RXPKT_TCP_CS)
			flags |= M_CSUM_TCPv6;
		if (csum & URE_RXPKT_UDP_CS)
			flags |= M_CSUM_UDPv6;
	}

	flags &= enabled;
	if (__predict_false((flags & M_CSUM_IPv4) &&
	    (misc & URE_RXPKT_IP_F)))
		flags |= M_CSUM_IPv4_BAD;
	if (__predict_false(
	   ((flags & (M_CSUM_TCPv4 | M_CSUM_TCPv6)) && (misc & URE_RXPKT_TCP_F))
	|| ((flags & (M_CSUM_UDPv4 | M_CSUM_UDPv6)) && (misc & URE_RXPKT_UDP_F))
	))
		flags |= M_CSUM_TCP_UDP_BAD;

	return flags;
}

static unsigned
ure_uno_tx_prepare(struct usbnet *un, struct mbuf *m, struct usbnet_chain *c)
{
	struct ure_txpkt txhdr;
	uint32_t frm_len = 0;
	uint8_t *buf = c->unc_buf;

	if ((unsigned)m->m_pkthdr.len > un->un_tx_bufsz - sizeof(txhdr))
		return 0;

	/* header */
	txhdr.ure_pktlen = htole32(m->m_pkthdr.len | URE_TXPKT_TX_FS |
	    URE_TXPKT_TX_LS);
	txhdr.ure_csum = htole32(ure_txcsum(m));
	memcpy(buf, &txhdr, sizeof(txhdr));
	buf += sizeof(txhdr);
	frm_len = sizeof(txhdr);

	/* packet */
	m_copydata(m, 0, m->m_pkthdr.len, buf);
	frm_len += m->m_pkthdr.len;

	DPRINTFN(2, ("tx %d bytes\n", frm_len));

	return frm_len;
}

/*
 * We need to calculate L4 checksum in software, if the offset of
 * L4 header is larger than 0x7ff = 2047.
 */
static uint32_t
ure_txcsum(struct mbuf *m)
{
	struct ether_header *eh;
	int flags = m->m_pkthdr.csum_flags;
	uint32_t data = m->m_pkthdr.csum_data;
	uint32_t reg = 0;
	int l3off, l4off;
	uint16_t type;

	if (flags == 0)
		return 0;

	if (__predict_true(m->m_len >= (int)sizeof(*eh))) {
		eh = mtod(m, struct ether_header *);
		type = eh->ether_type;
	} else
		m_copydata(m, offsetof(struct ether_header, ether_type),
		    sizeof(type), &type);
	switch (type = htons(type)) {
	case ETHERTYPE_IP:
	case ETHERTYPE_IPV6:
		l3off = ETHER_HDR_LEN;
		break;
	case ETHERTYPE_VLAN:
		l3off = ETHER_HDR_LEN + ETHER_VLAN_ENCAP_LEN;
		break;
	default:
		return 0;
	}

	if (flags & (M_CSUM_TCPv4 | M_CSUM_UDPv4)) {
		l4off = l3off + M_CSUM_DATA_IPv4_IPHL(data);
		if (__predict_false(l4off > URE_L4_OFFSET_MAX)) {
			in_undefer_cksum(m, l3off, flags);
			return 0;
		}
		reg |= URE_TXPKT_IPV4_CS;
		if (flags & M_CSUM_TCPv4)
			reg |= URE_TXPKT_TCP_CS;
		else
			reg |= URE_TXPKT_UDP_CS;
		reg |= l4off << URE_L4_OFFSET_SHIFT;
	}
#ifdef INET6
	else if (flags & (M_CSUM_TCPv6 | M_CSUM_UDPv6)) {
		l4off = l3off + M_CSUM_DATA_IPv6_IPHL(data);
		if (__predict_false(l4off > URE_L4_OFFSET_MAX)) {
			in6_undefer_cksum(m, l3off, flags);
			return 0;
		}
		reg |= URE_TXPKT_IPV6_CS;
		if (flags & M_CSUM_TCPv6)
			reg |= URE_TXPKT_TCP_CS;
		else
			reg |= URE_TXPKT_UDP_CS;
		reg |= l4off << URE_L4_OFFSET_SHIFT;
	}
#endif
	else if (flags & M_CSUM_IPv4)
		reg |= URE_TXPKT_IPV4_CS;

	return reg;
}

#ifdef _MODULE
#include "ioconf.c"
#endif

USBNET_MODULE(ure)
