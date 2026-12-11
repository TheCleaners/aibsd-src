/*	$NetBSD$	*/

/*-
 * Copyright (c) 2018 Stormshield.
 * Copyright (c) 2018 Semihalf.
 * Copyright (c) 2026 The aiBSD contributors.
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT,
 * INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
 * STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
 * ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

/*
 * TPM 2.0 behind the command response buffer (CRB) interface, as ACPI
 * describes it: the TPM2 table gives the address of a control area and
 * a start method.  A command is copied whole into a buffer the control
 * area points to, started, and its response read back whole from a
 * buffer (often the same one).
 *
 * Trusted Computing Group, TCG PC Client Platform TPM Profile
 * Specification for TPM 2.0 (PTP), section `CRB Interface'; TCG ACPI
 * Specification, section `Start Method'.
 *
 * Derived from FreeBSD's sys/dev/tpm/tpm_crb.c.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>

#include <sys/atomic.h>
#include <sys/bus.h>
#include <sys/device.h>
#include <sys/endian.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/proc.h>
#include <sys/systm.h>

#include <dev/ic/tpmreg.h>
#include <dev/ic/tpmvar.h>

#include <dev/acpi/acpireg.h>
#include <dev/acpi/acpivar.h>
#include <dev/acpi/tpm_crbvar.h>

#if defined(__x86_64__) || defined(__i386__)
#include <x86/cputypes.h>
#include <x86/cpuvar.h>
#endif

#define _COMPONENT	ACPI_RESOURCE_COMPONENT
ACPI_MODULE_NAME	("tpm_crb")

/*
 * Locality registers, relative to the start of the ACPI memory
 * resource.  Only the PTP register layout has them, in the 64 bytes
 * before the control area.
 */
#define	TPM_LOC_STATE			0x00
#define	TPM_LOC_CTRL			0x08
#define	TPM_LOC_STS			0x0c
#define	TPM_CRB_INTF_ID			0x30
#define	TPM_CRB_LOCALITY_SIZE		0x40

#define	TPM_LOC_STATE_ASSIGNED		__BIT(1)
#define	TPM_LOC_STATE_VALID		__BIT(7)

#define	TPM_LOC_CTRL_REQUEST		__BIT(0)
#define	TPM_LOC_CTRL_RELINQUISH		__BIT(1)

/*
 * Control area, relative to the ControlAddress of the TPM2 table.
 */
#define	TPM_CRB_CTRL_REQ		0x00
#define	TPM_CRB_CTRL_STS		0x04
#define	TPM_CRB_CTRL_CANCEL		0x08
#define	TPM_CRB_CTRL_START		0x0c
#define	TPM_CRB_INT_ENABLE		0x10
#define	TPM_CRB_INT_STS			0x14
#define	TPM_CRB_CTRL_CMD_SIZE		0x18
#define	TPM_CRB_CTRL_CMD_LADDR		0x1c
#define	TPM_CRB_CTRL_CMD_HADDR		0x20
#define	TPM_CRB_CTRL_RSP_SIZE		0x24
#define	TPM_CRB_CTRL_RSP_ADDR		0x28
#define	TPM_CRB_CTRL_SIZE		0x30

#define	TPM_CRB_CTRL_REQ_GO_READY	__BIT(0)
#define	TPM_CRB_CTRL_REQ_GO_IDLE	__BIT(1)

#define	TPM_CRB_CTRL_STS_ERR		__BIT(0)
#define	TPM_CRB_CTRL_STS_IDLE		__BIT(1)

#define	TPM_CRB_CTRL_CANCEL_CMD		1
#define	TPM_CRB_CTRL_CANCEL_CLEAR	0

#define	TPM_CRB_CTRL_START_CMD		__BIT(0)

#define	TPM_CRB_INT_ENABLE_GLOBAL	__BIT(31)

/*
 * Timeouts of the PTP, in microseconds.  A TPM 2.0 does not report
 * them; what a command may take depends on the command.
 */
#define	TPM_CRB_TIMEOUT_B		2000000
#define	TPM_CRB_TIMEOUT_C		200000
/* Key generation takes far longer than any timeout of the PTP. */
#define	TPM_CRB_TIMEOUT_LONG		40000000

/* Commands and responses as the rest of the driver sizes them. */
#define	TPM_CRB_BUFSIZE			0x1000

/* [TPM20-LIB], Part 2 `Structures', `TPM_CC Listing' */
#define	TPM2_CC_CreatePrimary		0x00000131
#define	TPM2_CC_SequenceComplete	0x0000013e
#define	TPM2_CC_Create			0x00000153
#define	TPM2_CC_SequenceUpdate		0x0000015c
#define	TPM2_CC_GetCapability		0x0000017a
#define	TPM2_CC_PCR_Extend		0x00000182
#define	TPM2_CC_EventSequenceComplete	0x00000185
#define	TPM2_CC_HashSequenceStart	0x00000186
#define	TPM2_CC_CreateLoaded		0x00000191

struct tpm_crb;

/* What a start method adds to the register protocol. */
struct tpm_crb_method {
	uint32_t	cm_method;	/* StartMethod of the TPM2 table */
	const char	*cm_name;
	/* Set up from the table's method-specific data. */
	int		(*cm_attach)(struct tpm_crb *, const void *, size_t);
	void		(*cm_detach)(struct tpm_crb *);
	/*
	 * Tell the TPM that a register changed: a state request, a
	 * started command, a cancellation.  The argument is how long to
	 * wait for it to take notice, in microseconds; zero not to wait.
	 */
	int		(*cm_statechange)(struct tpm_crb *, int);
	int		(*cm_cmdready)(struct tpm_crb *, int);
	int		(*cm_cancel)(struct tpm_crb *, int);
	/*
	 * The TPM may not acknowledge idle and ready requests: find
	 * out whether it does.
	 */
	bool		cm_probe_idle;
	/* The TPM answers through system management mode. */
	bool		cm_smm;
};

struct tpm_crb_map {
	volatile uint8_t	*m_va;
	size_t			m_size;
	bool			m_mapped;	/* a mapping of its own */
};

struct tpm_crb {
	device_t		c_dev;
	ACPI_HANDLE		c_handle;
	const struct tpm_crb_method *c_method;

	/* The ACPI memory resource, if there is one. */
	ACPI_PHYSICAL_ADDRESS	c_res_base;
	size_t			c_res_size;
	struct tpm_crb_map	c_res;

	struct tpm_crb_map	c_ctrl;
	struct tpm_crb_map	c_cmd;
	struct tpm_crb_map	c_rsp;
	bool			c_has_locality;
	bool			c_no_idle;	/* no idle and ready states */

	/* Pluton: mailbox registers outside the control area. */
	struct tpm_crb_map	c_pluton_start;
	struct tpm_crb_map	c_pluton_reply;

	/*
	 * The command being collected, then the response being handed
	 * out.  Guarded by whatever serializes the transport: the
	 * softc's lock, or autoconfiguration and suspend.
	 */
	uint8_t			*c_buf;
	size_t			c_bufsize;
	size_t			c_len;
	size_t			c_off;
	bool			c_response;
};

static int	tpm_crb_acpi_start_attach(struct tpm_crb *, const void *,
		    size_t);
static int	tpm_crb_acpi_start_invoke(struct tpm_crb *, int);
static int	tpm_crb_pluton_attach(struct tpm_crb *, const void *, size_t);
static void	tpm_crb_pluton_detach(struct tpm_crb *);
static int	tpm_crb_pluton_doorbell(struct tpm_crb *, int);
static int	tpm_crb_pluton_cmdready(struct tpm_crb *, int);

static const struct tpm_crb_method tpm_crb_methods[] = {
	{
		.cm_method = ACPI_TPM2_COMMAND_BUFFER,
		.cm_name = "CRB",
	},
	{
		/*
		 * After setting the start or the cancel register, ask
		 * the firmware to act on the control area.  Much
		 * firmware using this method does not acknowledge state
		 * requests.
		 */
		.cm_method = ACPI_TPM2_START_METHOD,
		.cm_name = "CRB, ACPI start",
		.cm_attach = tpm_crb_acpi_start_attach,
		.cm_cmdready = tpm_crb_acpi_start_invoke,
		.cm_cancel = tpm_crb_acpi_start_invoke,
		.cm_probe_idle = true,
		.cm_smm = true,
	},
	{
		/* The same, announced as a CRB with an ACPI start. */
		.cm_method = ACPI_TPM2_COMMAND_BUFFER_WITH_START_METHOD,
		.cm_name = "CRB with ACPI start",
		.cm_attach = tpm_crb_acpi_start_attach,
		.cm_cmdready = tpm_crb_acpi_start_invoke,
		.cm_cancel = tpm_crb_acpi_start_invoke,
		.cm_probe_idle = true,
		.cm_smm = true,
	},
	{
		.cm_method = ACPI_TPM2_COMMAND_BUFFER_WITH_PLUTON,
		.cm_name = "CRB, Pluton",
		.cm_attach = tpm_crb_pluton_attach,
		.cm_detach = tpm_crb_pluton_detach,
		.cm_statechange = tpm_crb_pluton_doorbell,
		.cm_cmdready = tpm_crb_pluton_cmdready,
	},
};

static const struct tpm_crb_method *
tpm_crb_method_lookup(uint32_t method)
{
	size_t i;

	for (i = 0; i < __arraycount(tpm_crb_methods); i++) {
		if (tpm_crb_methods[i].cm_method == method)
			return &tpm_crb_methods[i];
	}
	return NULL;
}

bool
tpm_crb_acpi_supported(uint32_t method)
{

	return tpm_crb_method_lookup(method) != NULL;
}

/* -------------------------------------------------------------------------- */

/*
 * Register access.  ACPI systems are little-endian, and the PTP wants
 * every register accessed whole and naturally aligned.
 */

static inline uint32_t
tpm_crb_read_4(const struct tpm_crb_map *m, size_t off)
{

	KASSERT(off + 4 <= m->m_size);
	return le32toh(*(volatile uint32_t *)(m->m_va + off));
}

static inline void
tpm_crb_write_4(const struct tpm_crb_map *m, size_t off, uint32_t val)
{

	KASSERT(off + 4 <= m->m_size);
	*(volatile uint32_t *)(m->m_va + off) = htole32(val);
}

static void
tpm_crb_copyin(const struct tpm_crb_map *m, const uint8_t *src, size_t len)
{
	size_t i;

	KASSERT(len <= m->m_size);
	for (i = 0; i < len; i++)
		m->m_va[i] = src[i];
}

static void
tpm_crb_copyout(const struct tpm_crb_map *m, size_t off, uint8_t *dst,
    size_t len)
{
	size_t i;

	KASSERT(off + len <= m->m_size);
	for (i = 0; i < len; i++)
		dst[i] = m->m_va[off + i];
}

/*
 * Wait one clock tick, or a millisecond while there are no ticks yet.
 * Returns the time waited in microseconds.
 */
static int
tpm_crb_pause(void)
{

	if (cold) {
		DELAY(1000);
		return 1000;
	}
	(void)kpause("tpmcrb", /*intr*/false, /*timo*/1, /*lock*/NULL);
	return tick;
}

/* Wait for (register & mask) == val; true if it came to be. */
static bool
tpm_crb_wait(const struct tpm_crb_map *m, size_t off, uint32_t mask,
    uint32_t val, int timeout)
{

	for (;;) {
		/* Once more after the last pause. */
		if ((tpm_crb_read_4(m, off) & mask) == val)
			return true;
		if (timeout <= 0)
			return false;
		timeout -= tpm_crb_pause();
	}
}

static void
tpm_crb_dump(struct tpm_crb *crb)
{

	device_printf(crb->c_dev, "CRB req=%#x sts=%#x start=%#x cancel=%#x\n",
	    tpm_crb_read_4(&crb->c_ctrl, TPM_CRB_CTRL_REQ),
	    tpm_crb_read_4(&crb->c_ctrl, TPM_CRB_CTRL_STS),
	    tpm_crb_read_4(&crb->c_ctrl, TPM_CRB_CTRL_START),
	    tpm_crb_read_4(&crb->c_ctrl, TPM_CRB_CTRL_CANCEL));
	if (crb->c_has_locality)
		device_printf(crb->c_dev, "CRB loc_state=%#x loc_sts=%#x\n",
		    tpm_crb_read_4(&crb->c_res, TPM_LOC_STATE),
		    tpm_crb_read_4(&crb->c_res, TPM_LOC_STS));
	if (crb->c_pluton_start.m_va != NULL)
		device_printf(crb->c_dev, "Pluton start=%#x reply=%#x\n",
		    tpm_crb_read_4(&crb->c_pluton_start, 0),
		    tpm_crb_read_4(&crb->c_pluton_reply, 0));
}

/* -------------------------------------------------------------------------- */

/*
 * Mappings.  The buffers are often in memory the firmware reserved,
 * which is not bus space the machine-independent way can map, so
 * everything goes through ACPI's mapping of physical memory.  What
 * lies inside the device's memory resource uses that one mapping.
 */

static int
tpm_crb_map(struct tpm_crb *crb, struct tpm_crb_map *m, uint64_t addr,
    size_t size)
{
	const uint64_t start = crb->c_res_base;
	const uint64_t end = start + crb->c_res_size;	/* exclusive */

	if (addr == 0 || size == 0 || addr + size < addr)
		return EINVAL;
	/* An address beyond what this kernel can map. */
	if (addr + size - 1 > (uint64_t)~(paddr_t)0)
		return EFBIG;

	if (crb->c_res.m_va != NULL && addr < end && addr + size > start) {
		/* Straddling the resource: the firmware's tables are off. */
		if (addr < start || addr + size > end)
			return EINVAL;
		m->m_va = crb->c_res.m_va + (addr - start);
		m->m_mapped = false;
	} else {
		m->m_va = AcpiOsMapMemory(addr, size);
		if (m->m_va == NULL)
			return ENOMEM;
		m->m_mapped = true;
	}
	m->m_size = size;
	return 0;
}

static void
tpm_crb_unmap(struct tpm_crb_map *m)
{

	if (m->m_mapped)
		AcpiOsUnmapMemory(__UNVOLATILE(m->m_va), m->m_size);
	memset(m, 0, sizeof(*m));
}

static int
tpm_crb_map_buffer(struct tpm_crb *crb, struct tpm_crb_map *m, uint64_t addr,
    uint32_t size)
{
	const uint64_t start = crb->c_res_base;
	const uint64_t end = start + crb->c_res_size;	/* exclusive */

	/* Nothing longer is ever transferred. */
	size = MIN(size, TPM_CRB_BUFSIZE);
	/*
	 * Firmware reports buffers longer than the memory resource they
	 * lie in.  Believe the resource.
	 */
	if (crb->c_res.m_va != NULL && addr >= start && addr < end &&
	    end - addr < size)
		size = end - addr;
	if (size < sizeof(struct tpm_header))
		return EINVAL;
	return tpm_crb_map(crb, m, addr, size);
}

/* -------------------------------------------------------------------------- */

/*
 * Locality 0, idle and ready.
 */

static bool
tpm_crb_request_locality(struct tpm_crb *crb)
{
	const uint32_t mask = TPM_LOC_STATE_VALID | TPM_LOC_STATE_ASSIGNED;

	if (!crb->c_has_locality)
		return true;

	tpm_crb_write_4(&crb->c_res, TPM_LOC_CTRL, TPM_LOC_CTRL_REQUEST);
	return tpm_crb_wait(&crb->c_res, TPM_LOC_STATE, mask, mask,
	    TPM_CRB_TIMEOUT_C);
}

static void
tpm_crb_relinquish_locality(struct tpm_crb *crb)
{
	const uint32_t mask = TPM_LOC_STATE_VALID | TPM_LOC_STATE_ASSIGNED;

	if (!crb->c_has_locality)
		return;

	tpm_crb_write_4(&crb->c_res, TPM_LOC_CTRL, TPM_LOC_CTRL_RELINQUISH);

	/*
	 * Wait for the TPM to act on it: a request that follows at once
	 * could otherwise see the old assignment and go ahead just
	 * before the locality goes away.
	 */
	if (!tpm_crb_wait(&crb->c_res, TPM_LOC_STATE, mask,
		TPM_LOC_STATE_VALID, TPM_CRB_TIMEOUT_C)) {
		device_printf(crb->c_dev,
		    "locality not relinquished, loc_state=%#x\n",
		    tpm_crb_read_4(&crb->c_res, TPM_LOC_STATE));
	}
}

static bool
tpm_crb_state_request(struct tpm_crb *crb, uint32_t req)
{

	if (crb->c_no_idle)
		return true;

	tpm_crb_write_4(&crb->c_ctrl, TPM_CRB_CTRL_REQ, req);
	if (crb->c_method->cm_statechange != NULL &&
	    (*crb->c_method->cm_statechange)(crb, TPM_CRB_TIMEOUT_C) != 0)
		return false;

	/* The TPM clears the request to acknowledge it. */
	return tpm_crb_wait(&crb->c_ctrl, TPM_CRB_CTRL_REQ, req, 0,
	    TPM_CRB_TIMEOUT_C);
}

static bool
tpm_crb_cancel(struct tpm_crb *crb)
{

	tpm_crb_write_4(&crb->c_ctrl, TPM_CRB_CTRL_CANCEL,
	    TPM_CRB_CTRL_CANCEL_CMD);
	if (crb->c_method->cm_cancel != NULL)
		(void)(*crb->c_method->cm_cancel)(crb, 0);
	if (!tpm_crb_wait(&crb->c_ctrl, TPM_CRB_CTRL_START, ~0U, 0,
		TPM_CRB_TIMEOUT_B)) {
		device_printf(crb->c_dev, "command not cancelled\n");
		return false;
	}
	tpm_crb_write_4(&crb->c_ctrl, TPM_CRB_CTRL_CANCEL,
	    TPM_CRB_CTRL_CANCEL_CLEAR);
	return true;
}

/* How long the TPM may take over a command, in microseconds. */
static int
tpm_crb_command_timeout(uint32_t cc)
{

	switch (cc) {
	case TPM2_CC_CreatePrimary:
	case TPM2_CC_Create:
	case TPM2_CC_CreateLoaded:
		return TPM_CRB_TIMEOUT_LONG;
	case TPM2_CC_SequenceComplete:
	case TPM2_CC_Startup:
	case TPM2_CC_SequenceUpdate:
	case TPM2_CC_GetCapability:
	case TPM2_CC_PCR_Extend:
	case TPM2_CC_EventSequenceComplete:
	case TPM2_CC_HashSequenceStart:
		return TPM_CRB_TIMEOUT_C;
	default:
		return TPM_CRB_TIMEOUT_B;
	}
}

/*
 * Run the command of c_len bytes in c_buf, and leave its response
 * there.
 */
static int
tpm_crb_transmit(struct tpm_crb *crb)
{
	struct tpm_header hdr;
	uint32_t cc, rsplen;
	bool started = false;
	int timeout, error;

	if (crb->c_len < sizeof(hdr))
		return EINVAL;
	if (crb->c_len > crb->c_cmd.m_size)
		return E2BIG;
	memcpy(&hdr, crb->c_buf, sizeof(hdr));
	cc = be32toh(hdr.code);

	if (!tpm_crb_request_locality(crb)) {
		device_printf(crb->c_dev, "no locality\n");
		return EIO;
	}

	/*
	 * Not before the locality is ours: some implementations have
	 * nothing meaningful in the control area until then.
	 */
	if (tpm_crb_read_4(&crb->c_ctrl, TPM_CRB_CTRL_STS) &
	    TPM_CRB_CTRL_STS_ERR) {
		device_printf(crb->c_dev, "TPM reports a fatal error\n");
		error = EIO;
		goto out;
	}

	/* So that this command is not cancelled. */
	tpm_crb_write_4(&crb->c_ctrl, TPM_CRB_CTRL_CANCEL,
	    TPM_CRB_CTRL_CANCEL_CLEAR);

	/* Through idle to ready: that clears whatever was left. */
	if (!(tpm_crb_read_4(&crb->c_ctrl, TPM_CRB_CTRL_STS) &
		TPM_CRB_CTRL_STS_IDLE) &&
	    !tpm_crb_state_request(crb, TPM_CRB_CTRL_REQ_GO_IDLE)) {
		device_printf(crb->c_dev, "TPM does not go idle\n");
		error = EIO;
		goto out;
	}
	if (!tpm_crb_state_request(crb, TPM_CRB_CTRL_REQ_GO_READY)) {
		device_printf(crb->c_dev, "TPM does not get ready\n");
		error = EIO;
		goto out;
	}

	timeout = tpm_crb_command_timeout(cc);

	tpm_crb_copyin(&crb->c_cmd, crb->c_buf, crb->c_len);
	membar_sync();
	tpm_crb_write_4(&crb->c_ctrl, TPM_CRB_CTRL_START,
	    TPM_CRB_CTRL_START_CMD);
	started = true;

	if (crb->c_method->cm_cmdready != NULL &&
	    (*crb->c_method->cm_cmdready)(crb, timeout) != 0) {
		device_printf(crb->c_dev, "start method failed, command %#x\n",
		    cc);
		if (!tpm_crb_cancel(crb)) {
			error = EIO;
			goto out;
		}
	}

	/* The TPM clears the start register when the response is there. */
	if (!tpm_crb_wait(&crb->c_ctrl, TPM_CRB_CTRL_START, ~0U, 0, timeout)) {
		device_printf(crb->c_dev,
		    "command %#x not finished after %d ms\n", cc,
		    timeout / 1000);
		tpm_crb_dump(crb);
		/* A cancelled command still answers, that it was. */
		if (!tpm_crb_cancel(crb)) {
			error = EIO;
			goto out;
		}
	}

	if (tpm_crb_read_4(&crb->c_ctrl, TPM_CRB_CTRL_STS) &
	    TPM_CRB_CTRL_STS_ERR) {
		device_printf(crb->c_dev,
		    "TPM reports a fatal error after command %#x\n", cc);
		error = EIO;
		goto out;
	}

	membar_sync();
	tpm_crb_copyout(&crb->c_rsp, 0, (uint8_t *)&hdr, sizeof(hdr));
	rsplen = be32toh(hdr.length);
	if (rsplen < sizeof(hdr) || rsplen > crb->c_rsp.m_size ||
	    rsplen > crb->c_bufsize) {
		device_printf(crb->c_dev, "response of %u bytes\n", rsplen);
		error = EIO;
		goto out;
	}
	memcpy(crb->c_buf, &hdr, sizeof(hdr));
	tpm_crb_copyout(&crb->c_rsp, sizeof(hdr), crb->c_buf + sizeof(hdr),
	    rsplen - sizeof(hdr));
	crb->c_len = rsplen;
	error = 0;

out:	if (error && started &&
	    (tpm_crb_read_4(&crb->c_ctrl, TPM_CRB_CTRL_START) &
		TPM_CRB_CTRL_START_CMD))
		(void)tpm_crb_cancel(crb);
	/*
	 * Let the TPM get idle before giving the locality up.  The next
	 * command asks for idle again where needed, so a failure here
	 * does not cost a finished command its response.
	 */
	if (!tpm_crb_state_request(crb, TPM_CRB_CTRL_REQ_GO_IDLE))
		device_printf(crb->c_dev, "TPM does not go idle\n");
	tpm_crb_relinquish_locality(crb);
	return error;
}

/* -------------------------------------------------------------------------- */

/*
 * The transport as the rest of the driver uses it: a write collects
 * the command, the end of the write runs it, a read hands the
 * response out.
 */

static int
tpm_crb_probe(bus_space_tag_t bt, bus_space_handle_t bh)
{

	/* Found through the TPM2 table, not by its registers. */
	return 0;
}

static int
tpm_crb_init(struct tpm_softc *sc)
{
	struct tpm_crb *crb = sc->sc_crb;
	uint64_t cmd_addr, rsp_addr;
	uint32_t cmd_size, rsp_size;
	int error = 0;

	/* Firmware describes TPMs that are switched off. */
	if (crb->c_has_locality &&
	    tpm_crb_read_4(&crb->c_res, TPM_CRB_INTF_ID) == 0xffffffff) {
		aprint_error_dev(sc->sc_dev, "no TPM at the ACPI address\n");
		return ENXIO;
	}

	if (!tpm_crb_request_locality(crb)) {
		aprint_error_dev(sc->sc_dev, "no locality\n");
		return EIO;
	}
	if (!tpm_crb_state_request(crb, TPM_CRB_CTRL_REQ_GO_READY)) {
		if (!crb->c_method->cm_probe_idle) {
			aprint_error_dev(sc->sc_dev,
			    "TPM does not get ready\n");
			error = EIO;
			goto out;
		}
		/*
		 * This one takes commands as they come, and the start
		 * method alone makes it look at the control area.
		 */
		aprint_debug_dev(sc->sc_dev, "no idle and ready states\n");
		crb->c_no_idle = true;
	}

	/* Polled: commands are rare and mostly short. */
	tpm_crb_write_4(&crb->c_ctrl, TPM_CRB_INT_ENABLE,
	    tpm_crb_read_4(&crb->c_ctrl, TPM_CRB_INT_ENABLE) &
	    ~TPM_CRB_INT_ENABLE_GLOBAL);

	/*
	 * The buffers, which may be one and the same.  The command
	 * address is two registers; the response address is one of 64
	 * bits, read in halves here as on 32-bit machines.
	 */
	cmd_addr = tpm_crb_read_4(&crb->c_ctrl, TPM_CRB_CTRL_CMD_LADDR);
	cmd_addr |= (uint64_t)tpm_crb_read_4(&crb->c_ctrl,
	    TPM_CRB_CTRL_CMD_HADDR) << 32;
	rsp_addr = tpm_crb_read_4(&crb->c_ctrl, TPM_CRB_CTRL_RSP_ADDR);
	rsp_addr |= (uint64_t)tpm_crb_read_4(&crb->c_ctrl,
	    TPM_CRB_CTRL_RSP_ADDR + 4) << 32;
	cmd_size = tpm_crb_read_4(&crb->c_ctrl, TPM_CRB_CTRL_CMD_SIZE);
	rsp_size = tpm_crb_read_4(&crb->c_ctrl, TPM_CRB_CTRL_RSP_SIZE);

	/* One buffer for both has one size. */
	if (cmd_size < sizeof(struct tpm_header) ||
	    rsp_size < sizeof(struct tpm_header) ||
	    (cmd_addr == rsp_addr && cmd_size != rsp_size)) {
		aprint_error_dev(sc->sc_dev,
		    "bad buffer sizes: command %u, response %u\n",
		    cmd_size, rsp_size);
		error = ENXIO;
		goto out;
	}
	error = tpm_crb_map_buffer(crb, &crb->c_cmd, cmd_addr, cmd_size);
	if (error) {
		aprint_error_dev(sc->sc_dev,
		    "cannot map the command buffer at %#"PRIx64": %d\n",
		    cmd_addr, error);
		goto out;
	}
	if (cmd_addr == rsp_addr) {
		crb->c_rsp = crb->c_cmd;
		crb->c_rsp.m_mapped = false;
	} else {
		error = tpm_crb_map_buffer(crb, &crb->c_rsp, rsp_addr,
		    rsp_size);
		if (error) {
			aprint_error_dev(sc->sc_dev, "cannot map the"
			    " response buffer at %#"PRIx64": %d\n",
			    rsp_addr, error);
			goto out;
		}
	}

out:	if (!tpm_crb_state_request(crb, TPM_CRB_CTRL_REQ_GO_IDLE)) {
		aprint_error_dev(sc->sc_dev, "TPM does not go idle\n");
		if (error == 0)
			error = EIO;
	}
	tpm_crb_relinquish_locality(crb);
	if (error)
		return error;

	crb->c_bufsize = MAX(crb->c_cmd.m_size, crb->c_rsp.m_size);
	crb->c_buf = kmem_zalloc(crb->c_bufsize, KM_SLEEP);

	aprint_normal_dev(sc->sc_dev, "TPM 2.0, %s, buffers of %zu and %zu"
	    " bytes\n", crb->c_method->cm_name, crb->c_cmd.m_size,
	    crb->c_rsp.m_size);

#if defined(__x86_64__) || defined(__i386__)
	/*
	 * AMD's firmware TPMs can hold every CPU up for the length of
	 * a command (AMD advisory PA-410), and random numbers are asked
	 * for all the time.  A discrete TPM on such a machine does not
	 * use this interface.
	 */
	if (cpu_vendor == CPUVENDOR_AMD) {
		aprint_verbose_dev(sc->sc_dev,
		    "not used as an entropy source\n");
		return 0;
	}
#endif
	/* The same goes for any TPM that answers in SMM. */
	if (crb->c_method->cm_smm)
		return 0;

	return tpm_rng_attach(sc);
}

static int
tpm_crb_start(struct tpm_softc *sc, int rw)
{
	struct tpm_crb *crb = sc->sc_crb;

	if (rw == UIO_READ) {
		if (!crb->c_response)
			return EIO;
		crb->c_off = 0;
		return 0;
	}

	crb->c_response = false;
	crb->c_len = 0;
	return 0;
}

static int
tpm_crb_read(struct tpm_softc *sc, void *buf, size_t len, size_t *count,
    int flags)
{
	struct tpm_crb *crb = sc->sc_crb;
	size_t n;

	if (!crb->c_response)
		return EIO;

	n = MIN(len, crb->c_len - crb->c_off);
	/* A caller that does not ask how much there was wants it all. */
	if (count == NULL && n != len)
		return EIO;
	memcpy(buf, crb->c_buf + crb->c_off, n);
	crb->c_off += n;
	if (count != NULL)
		*count = n;
	return 0;
}

static int
tpm_crb_write(struct tpm_softc *sc, const void *buf, size_t len)
{
	struct tpm_crb *crb = sc->sc_crb;

	if (crb->c_response)
		return EIO;
	if (len > crb->c_bufsize - crb->c_len ||
	    len > crb->c_cmd.m_size - crb->c_len)
		return E2BIG;
	memcpy(crb->c_buf + crb->c_len, buf, len);
	crb->c_len += len;
	return 0;
}

static int
tpm_crb_end(struct tpm_softc *sc, int rw, int err)
{
	struct tpm_crb *crb = sc->sc_crb;
	int error;

	if (rw == UIO_READ) {
		/* The response is handed out once. */
		crb->c_response = false;
		crb->c_len = 0;
		return err;
	}

	if (err) {
		crb->c_len = 0;
		return err;
	}
	error = tpm_crb_transmit(crb);
	if (error) {
		crb->c_len = 0;
		return error;
	}
	crb->c_off = 0;
	crb->c_response = true;
	return 0;
}

const struct tpm_intf tpm_intf_crb = {
	.version = CRB,
	.probe = tpm_crb_probe,
	.init = tpm_crb_init,
	.start = tpm_crb_start,
	.read = tpm_crb_read,
	.write = tpm_crb_write,
	.end = tpm_crb_end
};

/* -------------------------------------------------------------------------- */

/*
 * Attachment: what ACPI says about the TPM.
 */

int
tpm_crb_acpi_attach(struct tpm_softc *sc, ACPI_HANDLE handle,
    uint64_t res_base, uint64_t res_size)
{
	const struct tpm_crb_method *cm;
	ACPI_TABLE_TPM2 *tpm2;
	struct tpm_crb *crb;
	ACPI_STATUS rv;
	int error;

	rv = AcpiGetTable(ACPI_SIG_TPM2, 1, (ACPI_TABLE_HEADER **)&tpm2);
	if (ACPI_FAILURE(rv))
		return ENXIO;
	if (tpm2->Header.Length < sizeof(*tpm2) ||
	    (cm = tpm_crb_method_lookup(tpm2->StartMethod)) == NULL) {
		error = ENXIO;
		goto out;
	}

	crb = kmem_zalloc(sizeof(*crb), KM_SLEEP);
	crb->c_dev = sc->sc_dev;
	crb->c_handle = handle;
	crb->c_method = cm;
	sc->sc_crb = crb;

	if (res_size != 0) {
		crb->c_res.m_va = AcpiOsMapMemory(res_base, res_size);
		if (crb->c_res.m_va == NULL) {
			aprint_error_dev(sc->sc_dev,
			    "cannot map the registers\n");
			error = ENOMEM;
			goto fail;
		}
		crb->c_res.m_size = res_size;
		crb->c_res.m_mapped = true;
		crb->c_res_base = res_base;
		crb->c_res_size = res_size;
	}

	/*
	 * The table gives the address of the control area's first
	 * register.  Only the PTP's register layout has locality
	 * registers in the 64 bytes before it; an interface that is a
	 * control area and nothing else has other things there.
	 */
	if ((tpm2->ControlAddress & 7) != 0 ||
	    (error = tpm_crb_map(crb, &crb->c_ctrl, tpm2->ControlAddress,
		TPM_CRB_CTRL_SIZE)) != 0) {
		aprint_error_dev(sc->sc_dev,
		    "cannot map the control area at %#"PRIx64"\n",
		    (uint64_t)tpm2->ControlAddress);
		error = ENXIO;
		goto fail;
	}
	/*
	 * And only the plain method uses them: Pluton keeps a locality
	 * assigned after it was given up.
	 */
	crb->c_has_locality =
	    tpm2->StartMethod == ACPI_TPM2_COMMAND_BUFFER &&
	    crb->c_res.m_va != NULL &&
	    res_size >= TPM_CRB_LOCALITY_SIZE &&
	    tpm2->ControlAddress == res_base + TPM_CRB_LOCALITY_SIZE;

	if (cm->cm_attach != NULL) {
		error = (*cm->cm_attach)(crb, tpm2 + 1,
		    tpm2->Header.Length - sizeof(*tpm2));
		if (error)
			goto fail;
	}

	AcpiPutTable(&tpm2->Header);
	return 0;

fail:	tpm_crb_acpi_detach(sc);
out:	AcpiPutTable(&tpm2->Header);
	return error;
}

void
tpm_crb_acpi_detach(struct tpm_softc *sc)
{
	struct tpm_crb *crb = sc->sc_crb;

	if (crb == NULL)
		return;
	sc->sc_crb = NULL;

	if (crb->c_method->cm_detach != NULL)
		(*crb->c_method->cm_detach)(crb);
	if (crb->c_buf != NULL)
		kmem_free(crb->c_buf, crb->c_bufsize);
	tpm_crb_unmap(&crb->c_rsp);
	tpm_crb_unmap(&crb->c_cmd);
	tpm_crb_unmap(&crb->c_ctrl);
	tpm_crb_unmap(&crb->c_res);
	kmem_free(crb, sizeof(*crb));
}

/* -------------------------------------------------------------------------- */

/*
 * ACPI start: function 1 of the TPM's _DSM asks the firmware to look
 * at the control area.  TCG ACPI Specification, `ACPI Start Method'.
 */

#define	TPM_ACPI_START_REV	0
#define	TPM_ACPI_START_FUNC	1

/* 6bbf6cab-5463-4714-b7cd-f0203c0368d4 */
static uint8_t tpm_acpi_start_uuid[ACPI_UUID_LENGTH] = {
	0xab, 0x6c, 0xbf, 0x6b, 0x63, 0x54, 0x14, 0x47,
	0xb7, 0xcd, 0xf0, 0x20, 0x3c, 0x03, 0x68, 0xd4
};

static int
tpm_crb_acpi_start_attach(struct tpm_crb *crb, const void *data, size_t len)
{
	ACPI_INTEGER funcs;
	ACPI_STATUS rv;

	rv = acpi_dsm_query(crb->c_handle, tpm_acpi_start_uuid,
	    TPM_ACPI_START_REV, &funcs);
	if (ACPI_FAILURE(rv) || (funcs & __BIT(TPM_ACPI_START_FUNC)) == 0) {
		aprint_error_dev(crb->c_dev, "no ACPI start method\n");
		return ENXIO;
	}
	return 0;
}

static int
tpm_crb_acpi_start_invoke(struct tpm_crb *crb, int timeout)
{
	ACPI_INTEGER val;
	ACPI_STATUS rv;

	rv = acpi_dsm_integer(crb->c_handle, tpm_acpi_start_uuid,
	    TPM_ACPI_START_REV, TPM_ACPI_START_FUNC, NULL, &val);
	if (ACPI_FAILURE(rv)) {
		device_printf(crb->c_dev, "ACPI start method failed: %s\n",
		    AcpiFormatException(rv));
		return EIO;
	}
	if (val != 0) {
		device_printf(crb->c_dev, "ACPI start method returned %ju\n",
		    (uintmax_t)val);
		return EIO;
	}
	return 0;
}

/* -------------------------------------------------------------------------- */

/*
 * Pluton: a mailbox of two registers, whose addresses follow the TPM2
 * table, tells the security processor that the control area changed.
 */

struct tpm_crb_pluton_data {
	uint64_t	pd_startaddr;
	uint64_t	pd_replyaddr;
} __packed;

static int
tpm_crb_pluton_attach(struct tpm_crb *crb, const void *data, size_t len)
{
	struct tpm_crb_pluton_data pd;
	int error;

	if (len < sizeof(pd))
		return ENXIO;
	memcpy(&pd, data, sizeof(pd));

	/* Not necessarily inside the device's memory resource. */
	error = tpm_crb_map(crb, &crb->c_pluton_start,
	    le64toh(pd.pd_startaddr), sizeof(uint32_t));
	if (error == 0)
		error = tpm_crb_map(crb, &crb->c_pluton_reply,
		    le64toh(pd.pd_replyaddr), sizeof(uint32_t));
	if (error) {
		aprint_error_dev(crb->c_dev,
		    "cannot map the Pluton mailbox\n");
		tpm_crb_pluton_detach(crb);
	}
	return error;
}

static void
tpm_crb_pluton_detach(struct tpm_crb *crb)
{

	tpm_crb_unmap(&crb->c_pluton_reply);
	tpm_crb_unmap(&crb->c_pluton_start);
}

static int
tpm_crb_pluton_doorbell(struct tpm_crb *crb, int timeout)
{

	/* The reply register says it is ready for another notification. */
	if (!tpm_crb_wait(&crb->c_pluton_reply, 0, ~0U, 1,
		TPM_CRB_TIMEOUT_C)) {
		device_printf(crb->c_dev, "Pluton mailbox not ready\n");
		tpm_crb_dump(crb);
		return EIO;
	}

	tpm_crb_write_4(&crb->c_pluton_start, 0, 1);

	/* A state change waits for the notification to be taken. */
	if (timeout <= 0)
		return 0;
	if (!tpm_crb_wait(&crb->c_pluton_start, 0, ~0U, 0, timeout)) {
		device_printf(crb->c_dev,
		    "Pluton mailbox notification not taken\n");
		tpm_crb_dump(crb);
		return EIO;
	}
	return 0;
}

static int
tpm_crb_pluton_cmdready(struct tpm_crb *crb, int timeout)
{

	/* The end of the command shows in the start register. */
	return tpm_crb_pluton_doorbell(crb, 0);
}
