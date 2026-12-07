/*	$NetBSD: linux_i2c.c,v 1.7 2022/05/22 18:41:14 riastradh Exp $	*/

/*-
 * Copyright (c) 2015 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Taylor R. Campbell.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: linux_i2c.c,v 1.7 2022/05/22 18:41:14 riastradh Exp $");

#include <sys/types.h>
#include <sys/errno.h>
#include <sys/atomic.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/queue.h>		/* XXX include order botch: i2cvar.h needs */

#include <dev/i2c/i2cvar.h>
#include <dev/i2c/i2c_bitbang.h> /* XXX include order botch */

#include <linux/kconfig_netbsd.h>
#ifdef CONFIG_OF
#include <dev/fdt/fdtvar.h>
#endif

#include <linux/i2c.h>
#include <linux/i2c-algo-bit.h>
#include <linux/kernel.h>
#include <linux/of.h>
#include <linux/slab.h>

static int	netbsd_i2c_transfer(i2c_tag_t, struct i2c_msg *, int);
static i2c_op_t	linux_i2c_flags_op(uint16_t, bool);
static int	linux_i2c_flags_flags(uint16_t);
static uint32_t	linux_i2cbb_functionality(struct i2c_adapter *);
static int	linux_i2cbb_xfer(struct i2c_adapter *, struct i2c_msg *, int);
static void	linux_i2cbb_set_bits(void *, uint32_t);
static uint32_t	linux_i2cbb_read_bits(void *);
static void	linux_i2cbb_set_dir(void *, uint32_t);
static int	linux_i2cbb_send_start(void *, int);
static int	linux_i2cbb_send_stop(void *, int);
static int	linux_i2cbb_initiate_xfer(void *, i2c_addr_t, int);
static int	linux_i2cbb_read_byte(void *, uint8_t *, int);
static int	linux_i2cbb_write_byte(void *, uint8_t, int);

/*
 * Adapter operations.
 */

static volatile unsigned linux_i2c_adapter_nr;

/* The adapter's memory belongs to its driver: nothing to free.  */
static void
linux_i2c_adapter_release(struct device *dev __unused)
{
}

int
i2c_add_adapter(struct i2c_adapter *adapter)
{
	int error;

	KASSERT(!adapter->nbsd_added);
	adapter->nr = (int)atomic_inc_uint_nv(&linux_i2c_adapter_nr) - 1;
	if (adapter->timeout == 0)
		adapter->timeout = hz;
	device_initialize(&adapter->dev);
	adapter->dev.release = linux_i2c_adapter_release;
	error = dev_set_name(&adapter->dev, "i2c-%d", adapter->nr);
	if (error) {
		put_device(&adapter->dev);
		return error;
	}
	adapter->nbsd_added = true;
	return 0;
}

/*
 * As Linux's, a no-op for an adapter that was never added or is already
 * deleted: drivers unregister unconditionally what they registered only
 * for some connectors (amdgpu_dm's DP aux channel, on every connector).
 */
void
i2c_del_adapter(struct i2c_adapter *adapter)
{

	if (!adapter->nbsd_added)
		return;
	adapter->nbsd_added = false;
	put_device(&adapter->dev);
}

static void
linux_i2c_del_adapter_action(void *adapter)
{

	i2c_del_adapter(adapter);
}

/* i2c_add_adapter, with i2c_del_adapter when dev's driver detaches.  */
int
devm_i2c_add_adapter(struct device *dev, struct i2c_adapter *adapter)
{
	int error;

	error = i2c_add_adapter(adapter);
	if (error)
		return error;
	return devm_add_action_or_reset(dev, linux_i2c_del_adapter_action,
	    adapter);
}

/*
 * Client operations: operations with a particular i2c slave device.
 */

struct i2c_client *
i2c_new_device(struct i2c_adapter *adapter, const struct i2c_board_info *info)
{
	struct i2c_client *client;

	client = kmem_zalloc(sizeof(*client), KM_SLEEP);
	client->adapter = adapter;
	client->addr = info->addr;
	client->flags = info->flags;
	strlcpy(client->name, info->type, sizeof(client->name));

	return client;
}

void
i2c_unregister_device(struct i2c_client *client)
{

	kmem_free(client, sizeof(*client));
}

int
i2c_master_send(const struct i2c_client *client, const char *buf, int count)
{
	struct i2c_msg msg = {
		.addr = client->addr,
		.flags = client->flags & I2C_M_TEN,
		.len = count,
		.buf = __UNCONST(buf),
	};
	int ret;

	KASSERT(0 <= count);

	ret = i2c_transfer(client->adapter, &msg, 1);
	if (ret <= 0)
		return ret;

	return count;
}

int
i2c_master_recv(const struct i2c_client *client, char *buf, int count)
{
	struct i2c_msg msg = {
		.addr = client->addr,
		.flags = (client->flags & I2C_M_TEN) | I2C_M_RD,
		.len = count,
		.buf = buf,
	};
	int ret;

	ret = i2c_transfer(client->adapter, &msg, 1);
	if (ret <= 0)
		return ret;

	return count;
}

/*
 * Adapter operations: operations over an i2c bus via a particular
 * controller.
 */

int
__i2c_transfer(struct i2c_adapter *adapter, struct i2c_msg *msgs, int n)
{
	unsigned timeout = adapter->timeout > 0 ? adapter->timeout : hz;
	unsigned start = getticks();
	int ret, nretries = 0;

	do {
		ret = (*adapter->algo->master_xfer)(adapter, msgs, n);
		if (ret != -EAGAIN)
			break;
	} while (nretries++ < adapter->retries &&
	    getticks() - start < timeout);

	return ret;
}

int
i2c_transfer(struct i2c_adapter *adapter, struct i2c_msg *msgs, int n)
{
	int ret;

	if (adapter->lock_ops)
		(*adapter->lock_ops->lock_bus)(adapter, 0);
	ret = __i2c_transfer(adapter, msgs, n);
	if (adapter->lock_ops)
		(*adapter->lock_ops->unlock_bus)(adapter, 0);

	return ret;
}

/*
 * Linux messages as NetBSD i2c operations, the bus held by the caller.
 * A write followed by a read of the same device is one operation, the
 * write as its command and the read as its data, with a repeated start
 * between (EDID, register reads); other messages go one by one.
 */
static int
netbsd_i2c_transfer(i2c_tag_t i2c, struct i2c_msg *msgs, int n)
{
	int i;
	int error;

	for (i = 0; i < n; i++) {
		const i2c_op_t op = linux_i2c_flags_op(msgs[i].flags,
		    ((i + 1) == n));
		const int flags = linux_i2c_flags_flags(msgs[i].flags);

		if (!ISSET(msgs[i].flags, I2C_M_RD | I2C_M_STOP) &&
		    i + 1 < n && ISSET(msgs[i + 1].flags, I2C_M_RD) &&
		    msgs[i + 1].addr == msgs[i].addr) {
			error = iic_exec(i2c,
			    linux_i2c_flags_op(msgs[i + 1].flags, i + 2 == n),
			    msgs[i].addr, msgs[i].buf, msgs[i].len,
			    msgs[i + 1].buf, msgs[i + 1].len,
			    linux_i2c_flags_flags(msgs[i + 1].flags));
			if (error)
				return -error;
			i++;
			continue;
		}

		switch (op) {
		case I2C_OP_READ:
		case I2C_OP_READ_WITH_STOP:
			error = iic_exec(i2c, op, msgs[i].addr,
			    NULL, 0, msgs[i].buf, msgs[i].len, flags);
			break;

		case I2C_OP_WRITE:
		case I2C_OP_WRITE_WITH_STOP:
			error = iic_exec(i2c, op, msgs[i].addr,
			    msgs[i].buf, msgs[i].len, NULL, 0, flags);
			break;

		default:
			error = EINVAL;
		}

		if (error)
			/* XXX errno NetBSD->Linux */
			return -error;
	}

	return n;
}

static i2c_op_t
linux_i2c_flags_op(uint16_t flags, bool stop)
{

	if (ISSET(flags, I2C_M_STOP))
		stop = true;

	if (ISSET(flags, I2C_M_RD))
		return (stop? I2C_OP_READ_WITH_STOP : I2C_OP_READ);
	else
		return (stop? I2C_OP_WRITE_WITH_STOP : I2C_OP_WRITE);
}

static int
linux_i2c_flags_flags(uint16_t flags __unused)
{

	return 0;
}

/*
 * Linux adapters on NetBSD i2c controllers (iic(4) tags), for drivers
 * that take a bus from the device tree (of_get_i2c_adapter_by_node:
 * an HDMI encoder's "ddc-i2c-bus" or "ddc").
 */
struct linux_iic_adapter {
	struct i2c_adapter	lia_adapter;
	i2c_tag_t		lia_tag;
};

static int
linux_iic_xfer(struct i2c_adapter *adapter, struct i2c_msg *msgs, int n)
{
	struct linux_iic_adapter *lia = container_of(adapter,
	    struct linux_iic_adapter, lia_adapter);
	int error, ret;

	if ((error = iic_acquire_bus(lia->lia_tag, 0)) != 0)
		return -error;
	ret = netbsd_i2c_transfer(lia->lia_tag, msgs, n);
	iic_release_bus(lia->lia_tag, 0);
	return ret;
}

static uint32_t
linux_iic_functionality(struct i2c_adapter *adapter __unused)
{
	return I2C_FUNC_I2C | I2C_FUNC_SMBUS_EMUL;
}

static const struct i2c_algorithm linux_iic_algo = {
	.master_xfer	= linux_iic_xfer,
	.functionality	= linux_iic_functionality,
};

#ifdef CONFIG_OF
/*
 * An adapter for the i2c controller of node np, or NULL if it has none
 * attached; i2c_put_adapter gives it back.
 */
struct i2c_adapter *
of_get_i2c_adapter_by_node(struct device_node *np)
{
	struct linux_iic_adapter *lia;
	i2c_tag_t tag;

	if (np == NULL || (tag = fdtbus_i2c_get_tag(np->phandle)) == NULL)
		return NULL;
	if ((lia = kzalloc(sizeof(*lia), GFP_KERNEL)) == NULL)
		return NULL;
	lia->lia_tag = tag;
	lia->lia_adapter.algo = &linux_iic_algo;
	lia->lia_adapter.retries = 3;
	strlcpy(lia->lia_adapter.name, np->full_name,
	    sizeof(lia->lia_adapter.name));
	if (i2c_add_adapter(&lia->lia_adapter) != 0) {
		kfree(lia);
		return NULL;
	}
	return &lia->lia_adapter;
}
#endif

/* Give back an adapter of_get_i2c_adapter_by_node made.  */
void
i2c_put_adapter(struct i2c_adapter *adapter)
{

	if (adapter == NULL || adapter->algo != &linux_iic_algo)
		return;
	i2c_del_adapter(adapter);
	kfree(container_of(adapter, struct linux_iic_adapter, lia_adapter));
}

/* Bit-banging */

const struct i2c_algorithm i2c_bit_algo = {
	.master_xfer	= linux_i2cbb_xfer,
	.functionality	= linux_i2cbb_functionality,
};

static uint32_t
linux_i2cbb_functionality(struct i2c_adapter *adapter __unused)
{
	uint32_t functions = 0;

	functions |= I2C_FUNC_I2C;
	functions |= I2C_FUNC_NOSTART;
	functions |= I2C_FUNC_SMBUS_EMUL;
	functions |= I2C_FUNC_SMBUS_READ_BLOCK_DATA;
	functions |= I2C_FUNC_SMBUS_BLOCK_PROC_CALL;
#if 0
	functions |= I2C_FUNC_10BIT_ADDR;
	functions |= I2C_FUNC_PROTOCOL_MANGLING;
#endif

	return functions;
}

static int
linux_i2cbb_xfer(struct i2c_adapter *adapter, struct i2c_msg *msgs, int n)
{
	struct i2c_algo_bit_data *const abd = adapter->algo_data;
	struct i2c_controller controller = {
		.ic_cookie		= abd,
		.ic_send_start		= linux_i2cbb_send_start,
		.ic_send_stop		= linux_i2cbb_send_stop,
		.ic_initiate_xfer	= linux_i2cbb_initiate_xfer,
		.ic_read_byte		= linux_i2cbb_read_byte,
		.ic_write_byte		= linux_i2cbb_write_byte,
	};
	i2c_tag_t i2c = &controller;
	int error;

	if (abd->pre_xfer) {
		error = (*abd->pre_xfer)(adapter);
		if (error)
			return error;
	}

	error = netbsd_i2c_transfer(i2c, msgs, n);

	if (abd->post_xfer)
		(*abd->post_xfer)(adapter);

	return error;
}

#define	LI2CBB_SDA	0x01
#define	LI2CBB_SCL	0x02
#define	LI2CBB_INPUT	0x04
#define	LI2CBB_OUTPUT	0x08

static struct i2c_bitbang_ops linux_i2cbb_ops = {
	.ibo_set_bits	= linux_i2cbb_set_bits,
	.ibo_set_dir	= linux_i2cbb_set_dir,
	.ibo_read_bits	= linux_i2cbb_read_bits,
	.ibo_bits	= {
		[I2C_BIT_SDA]		= LI2CBB_SDA,
		[I2C_BIT_SCL]		= LI2CBB_SCL,
		[I2C_BIT_INPUT]		= LI2CBB_INPUT,
		[I2C_BIT_OUTPUT]	= LI2CBB_OUTPUT,
	},
};

static void
linux_i2cbb_set_bits(void *cookie, uint32_t bits)
{
	struct i2c_algo_bit_data *const abd = cookie;

	(*abd->setsda)(abd->data, (ISSET(bits, LI2CBB_SDA)? 1 : 0));
	(*abd->setscl)(abd->data, (ISSET(bits, LI2CBB_SCL)? 1 : 0));
}

static uint32_t
linux_i2cbb_read_bits(void *cookie)
{
	struct i2c_algo_bit_data *const abd = cookie;
	uint32_t bits = 0;

	if ((*abd->getsda)(abd->data))
		bits |= LI2CBB_SDA;
	if ((*abd->getscl)(abd->data))
		bits |= LI2CBB_SCL;

	return bits;
}

static void
linux_i2cbb_set_dir(void *cookie __unused, uint32_t bits __unused)
{
	/* Linux doesn't do anything here...  */
}

static int
linux_i2cbb_send_start(void *cookie, int flags)
{

	return i2c_bitbang_send_start(cookie, flags, &linux_i2cbb_ops);
}

static int
linux_i2cbb_send_stop(void *cookie, int flags)
{

	return i2c_bitbang_send_stop(cookie, flags, &linux_i2cbb_ops);
}

static int
linux_i2cbb_initiate_xfer(void *cookie, i2c_addr_t addr, int flags)
{

	return i2c_bitbang_initiate_xfer(cookie, addr, flags,
	    &linux_i2cbb_ops);
}

static int
linux_i2cbb_read_byte(void *cookie, uint8_t *bytep, int flags)
{

	return i2c_bitbang_read_byte(cookie, bytep, flags, &linux_i2cbb_ops);
}

static int
linux_i2cbb_write_byte(void *cookie, uint8_t byte, int flags)
{

	return i2c_bitbang_write_byte(cookie, byte, flags, &linux_i2cbb_ops);
}
