/*	$NetBSD: i2c.h,v 1.14 2021/12/19 11:49:12 riastradh Exp $	*/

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

#ifndef _LINUX_I2C_H_
#define _LINUX_I2C_H_

#include <sys/types.h>
#include <sys/device_if.h>
#include <sys/queue.h>		/* XXX include order botch: i2cvar.h needs */
#include <sys/systm.h>

#include <dev/i2c/i2cvar.h>

#include <linux/device.h>
#include <linux/err.h>
#include <linux/mod_devicetable.h>
#include <linux/pm.h>
#include <linux/module.h>
#include <linux/mutex.h>

struct i2c_adapter;
struct i2c_algorithm;
struct i2c_msg;

#define	I2C_NAME_SIZE	20

/*
 * I2C_M_*: i2c_msg flags
 */
#define	I2C_M_RD		0x01 /* xfer is read, not write */
#define	I2C_M_NOSTART		0x02 /* don't initiate xfer */
#define	I2C_M_TEN		0x04 /* 10-bit chip address */
#define	I2C_M_STOP		0x08 /* send stop after msg */

/*
 * I2C_CLASS_*: i2c_adapter classes, which kinds of devices may be probed
 * on the bus
 */
#define	I2C_CLASS_HWMON	0x01
#define	I2C_CLASS_DDC	0x08
#define	I2C_CLASS_SPD	0x80

/*
 * I2C_FUNC_*: i2c_adapter functionality bits
 */
#define	I2C_FUNC_I2C			0x01
#define	I2C_FUNC_NOSTART		0x02
#define	I2C_FUNC_SMBUS_EMUL		0x04
#define	I2C_FUNC_SMBUS_READ_BLOCK_DATA	0x08
#define	I2C_FUNC_SMBUS_BLOCK_PROC_CALL	0x10
#define	I2C_FUNC_10BIT_ADDR		0x20

/*
 * struct i2c_msg: A single i2c message request on a particular
 * address.  Read if I2C_M_RD is set, write otherwise.
 */
struct i2c_msg {
	i2c_addr_t	addr;
	uint16_t	flags;	/* I2C_M_* */
	uint16_t	len;
	uint8_t		*buf;
};

/*
 * struct i2c_adapter_quirks: what an adapter cannot do -- message
 * combinations and lengths -- which transfers must respect.
 */
struct i2c_adapter_quirks {
	uint64_t	flags;		/* I2C_AQ_* */
	int		max_num_msgs;
	uint16_t	max_write_len;
	uint16_t	max_read_len;
	uint16_t	max_comb_1st_msg_len;
	uint16_t	max_comb_2nd_msg_len;
};

#define	I2C_AQ_COMB			__BIT(0) /* two messages at most */
#define	I2C_AQ_COMB_WRITE_FIRST		__BIT(1) /* first is a write */
#define	I2C_AQ_COMB_READ_SECOND		__BIT(2) /* second is a read */
#define	I2C_AQ_COMB_SAME_ADDR		__BIT(3) /* both to one address */
#define	I2C_AQ_COMB_WRITE_THEN_READ					      \
	(I2C_AQ_COMB | I2C_AQ_COMB_WRITE_FIRST | I2C_AQ_COMB_READ_SECOND |   \
	    I2C_AQ_COMB_SAME_ADDR)
#define	I2C_AQ_NO_CLK_STRETCH		__BIT(4)
#define	I2C_AQ_NO_ZERO_LEN_READ		__BIT(5)
#define	I2C_AQ_NO_ZERO_LEN_WRITE	__BIT(6)
#define	I2C_AQ_NO_ZERO_LEN						      \
	(I2C_AQ_NO_ZERO_LEN_READ | I2C_AQ_NO_ZERO_LEN_WRITE)
#define	I2C_AQ_NO_REP_START		__BIT(7)

/*
 * struct i2c_adapter: An i2c bus controller.  As in Linux, it is a
 * device of the driver model (dev), named i2c-N once added, child of
 * the device the driver sets as dev.parent; adapter data is its driver
 * data.  Adapters are not attached to NetBSD's iic(4).
 */
struct i2c_adapter {
	struct module			*owner;
	unsigned int			class;	/* I2C_CLASS_* */
	const struct i2c_algorithm	*algo;
	void				*algo_data;
	const struct i2c_lock_operations *lock_ops;
	int				timeout;	/* ticks */
	int				retries;
	struct device			dev;
	int				nr;
	char		 		name[48];
	const struct i2c_adapter_quirks	*quirks;
	bool				nbsd_added;	/* by i2c_add_adapter */
};

/*
 * struct i2c_algorithm: A procedure for transferring an i2c message on
 * an i2c bus, along with a set of flags describing its functionality.
 */
struct i2c_algorithm {
	int		(*master_xfer)(struct i2c_adapter *, struct i2c_msg *,
			    int);
	uint32_t	(*functionality)(struct i2c_adapter *);
};

/*
 * struct i2c_lock_operations: i2c bus lock operations.
 */
struct i2c_lock_operations {
	void	(*lock_bus)(struct i2c_adapter *, unsigned);
	int	(*trylock_bus)(struct i2c_adapter *, unsigned);
	void	(*unlock_bus)(struct i2c_adapter *, unsigned);
};

/*
 * struct i2c_board_info: Parameters to find an i2c bus and a slave on
 * it.  type is the name of an i2c driver; addr is the slave address;
 * platform_data is an extra parameter to pass to the i2c driver.
 */
struct i2c_board_info {
	char			type[I2C_NAME_SIZE];
	uint16_t		addr;
	uint16_t		flags;
	void			*platform_data;
};

#define	I2C_BOARD_INFO(board_type, board_addr)		\
	.type = (board_type),				\
	.addr = (board_addr)

/*
 * struct i2c_client: An i2c slave device at a particular address on a
 * particular bus.
 */
/*
 * A client is never bound to a driver here (no i2c driver core):
 * dev.driver stays NULL, and drivers take their no-driver paths.
 */
struct i2c_client {
	struct i2c_adapter	*adapter;
	uint16_t		addr;
	uint16_t		flags;
	char			name[I2C_NAME_SIZE];
	struct device		dev;
};

#define	I2C_MODULE_PREFIX	"i2c:"

static inline bool
i2c_client_has_driver(const struct i2c_client *client)
{

	return client != NULL && !IS_ERR(client) && client->dev.driver != NULL;
}

/*
 * struct i2c_device_id: Device id naming a class of i2c slave devices
 * and parameters to the driver for the devices.
 */
struct i2c_device_id {
	char		name[I2C_NAME_SIZE];
	unsigned long	driver_data;
};

/*
 * struct i2c_driver: a driver for a class of i2c devices, in Linux's
 * layout.  Nothing registers or binds them here.
 */
struct i2c_board_info;

struct i2c_driver {
	int	(*probe)(struct i2c_client *);
	void	(*remove)(struct i2c_client *);
	int	(*detect)(struct i2c_client *, struct i2c_board_info *);
	const struct i2c_device_id	*id_table;
	struct device_driver		driver;
};

#define	to_i2c_driver(d)	container_of(d, struct i2c_driver, driver)

/*
 * Adapter management: an adapter's device is initialized and named when
 * it is added, and released when it is deleted.  There is no global
 * list of adapters, so no client devices are probed on them.
 */
#define	i2c_add_adapter		linux_i2c_add_adapter
#define	i2c_del_adapter		linux_i2c_del_adapter
#define	devm_i2c_add_adapter	linux_devm_i2c_add_adapter

int	i2c_add_adapter(struct i2c_adapter *);
void	i2c_del_adapter(struct i2c_adapter *);
int	devm_i2c_add_adapter(struct device *, struct i2c_adapter *);

#define	i2c_put_adapter			linux_i2c_put_adapter
#define	of_get_i2c_adapter_by_node	linux_of_get_i2c_adapter_by_node

struct device_node;
void	i2c_put_adapter(struct i2c_adapter *);
struct i2c_adapter *
	of_get_i2c_adapter_by_node(struct device_node *);	/* CONFIG_OF */

static inline void *
i2c_get_adapdata(const struct i2c_adapter *adapter)
{

	return dev_get_drvdata(&adapter->dev);
}

static inline void
i2c_set_adapdata(struct i2c_adapter *adapter, void *data)
{

	dev_set_drvdata(&adapter->dev, data);
}

/* XXX Make the nm output a little more greppable...  */
#define	__i2c_transfer		linux___i2c_transfer
#define	i2c_master_recv		linux_i2c_master_recv
#define	i2c_master_send		linux_i2c_master_send
#define	i2c_new_device		linux_i2c_new_device
#define	i2c_transfer		linux_i2c_transfer
#define	i2c_unregister_device	linux_i2c_unregister_device

int	i2c_master_send(const struct i2c_client *, const char *, int);
int	i2c_master_recv(const struct i2c_client *, char *, int);
struct i2c_client *
	i2c_new_device(struct i2c_adapter *, const struct i2c_board_info *);
int	__i2c_transfer(struct i2c_adapter *, struct i2c_msg *, int);
int	i2c_transfer(struct i2c_adapter *, struct i2c_msg *, int);
void	i2c_unregister_device(struct i2c_client *);

/* A client device: as i2c_new_device, but failure is an error pointer.  */
static inline struct i2c_client *
i2c_new_client_device(struct i2c_adapter *adapter,
    const struct i2c_board_info *info)
{
	struct i2c_client *client = i2c_new_device(adapter, info);

	return client != NULL ? client : ERR_PTR(-ENOMEM);
}

/*
 * Hold the adapter's bus over several transfers (__i2c_transfer), by
 * the adapter's own lock operations.  An adapter without any has no bus
 * lock here: its transfers are serialized by its algorithm.
 */
#define	I2C_LOCK_ROOT_ADAPTER	__BIT(0)
#define	I2C_LOCK_SEGMENT	__BIT(1)

static inline void
i2c_lock_bus(struct i2c_adapter *adapter, unsigned flags)
{
	if (adapter->lock_ops)
		(*adapter->lock_ops->lock_bus)(adapter, flags);
}

static inline int
i2c_trylock_bus(struct i2c_adapter *adapter, unsigned flags)
{
	if (adapter->lock_ops)
		return (*adapter->lock_ops->trylock_bus)(adapter, flags);
	return 1;
}

static inline void
i2c_unlock_bus(struct i2c_adapter *adapter, unsigned flags)
{
	if (adapter->lock_ops)
		(*adapter->lock_ops->unlock_bus)(adapter, flags);
}

#include <linux/acpi.h>

/*
 * The adapter of a bus number of the platform's (firmware tables count
 * the SoC's I2C controllers), or of an ACPI I2C controller.  Those
 * controllers are driven by NetBSD's drivers and have no Linux
 * adapters, and the numbers of the adapters that DRM drivers add
 * themselves mean nothing to the firmware: there is none to find.
 */
static inline struct i2c_adapter *
i2c_get_adapter(int nr)
{
	(void)nr;
	return NULL;
}

#ifdef LINUX_ACPI
static inline struct i2c_adapter *
i2c_acpi_find_adapter_by_handle(acpi_handle handle)
{
	(void)handle;
	return NULL;
}

/*
 * An I2C connection among a device's ACPI resources (I2cSerialBus), in
 * Linux's spelling of ACPICA's structure, which is packed or not
 * depending on the kernel's options.
 */
#define	acpi_resource_i2c_serialbus	linux_acpi_resource_i2c_serialbus
struct linux_acpi_resource_i2c_serialbus {
	union {
		ACPI_RESOURCE_I2C_SERIALBUS	acpica;
		struct {
			char	pad0[offsetof(ACPI_RESOURCE_I2C_SERIALBUS,
				    ResourceSource)];
			struct {
				uint8_t		index;
				char		pad2[offsetof(
				    ACPI_RESOURCE_SOURCE, StringLength) - 1];
				uint16_t	string_length;
				char		pad3[offsetof(
				    ACPI_RESOURCE_SOURCE, StringPtr) -
				    offsetof(ACPI_RESOURCE_SOURCE,
				    StringLength) - 2];
				char		*string_ptr;
			} __packed resource_source;
		} __packed;
		struct {
			char	pad1[offsetof(ACPI_RESOURCE_I2C_SERIALBUS,
				    SlaveAddress)];
			uint16_t	slave_address;
		} __packed;
	};
};
CTASSERT(offsetof(struct linux_acpi_resource_i2c_serialbus,
	resource_source.string_ptr) ==
    offsetof(ACPI_RESOURCE_I2C_SERIALBUS, ResourceSource.StringPtr));
CTASSERT(sizeof(struct linux_acpi_resource_i2c_serialbus) ==
    sizeof(ACPI_RESOURCE_I2C_SERIALBUS));

static inline bool
i2c_acpi_get_i2c_resource(struct acpi_resource *ares,
    struct acpi_resource_i2c_serialbus **i2c)
{
	if (ares->Type != ACPI_RESOURCE_TYPE_SERIAL_BUS ||
	    ares->Data.CommonSerialBus.Type != ACPI_RESOURCE_SERIAL_TYPE_I2C)
		return false;
	*i2c = (void *)&ares->Data.I2cSerialBus;
	return true;
}
#endif	/* LINUX_ACPI */

#endif  /* _LINUX_I2C_H_ */
