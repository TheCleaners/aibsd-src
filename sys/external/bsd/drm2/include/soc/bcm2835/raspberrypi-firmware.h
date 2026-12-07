/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#ifndef _SOC_BCM2835_RASPBERRYPI_FIRMWARE_H_
#define _SOC_BCM2835_RASPBERRYPI_FIRMWARE_H_

/*
 * The Raspberry Pi firmware's mailbox property interface, as Linux's
 * drivers see it: a handle on the firmware node and single-tag
 * requests.  Tags and clock ids are the firmware's (the Raspberry Pi
 * firmware wiki's "Mailbox property interface").  Provided by the vc4
 * glue over evbarm/rpi's rpi_property.
 */

#include <sys/types.h>

struct device_node;
struct rpi_firmware;

/* Clock ids.  */
#define	RPI_FIRMWARE_EMMC_CLK_ID	1
#define	RPI_FIRMWARE_UART_CLK_ID	2
#define	RPI_FIRMWARE_ARM_CLK_ID		3
#define	RPI_FIRMWARE_CORE_CLK_ID	4
#define	RPI_FIRMWARE_V3D_CLK_ID		5
#define	RPI_FIRMWARE_H264_CLK_ID	6
#define	RPI_FIRMWARE_ISP_CLK_ID		7
#define	RPI_FIRMWARE_SDRAM_CLK_ID	8
#define	RPI_FIRMWARE_PIXEL_CLK_ID	9
#define	RPI_FIRMWARE_PWM_CLK_ID		10
#define	RPI_FIRMWARE_HEVC_CLK_ID	11
#define	RPI_FIRMWARE_EMMC2_CLK_ID	12
#define	RPI_FIRMWARE_M2MC_CLK_ID	13
#define	RPI_FIRMWARE_PIXEL_BVB_CLK_ID	14

/* Tags.  */
#define	RPI_FIRMWARE_GET_FIRMWARE_REVISION 0x00000001
#define	RPI_FIRMWARE_GET_CLOCK_RATE	0x00030002
#define	RPI_FIRMWARE_GET_MAX_CLOCK_RATE	0x00030004
#define	RPI_FIRMWARE_GET_MIN_CLOCK_RATE	0x00030007
#define	RPI_FIRMWARE_SET_CLOCK_RATE	0x00038002
#define	RPI_FIRMWARE_NOTIFY_DISPLAY_DONE 0x00030066

#define	rpi_firmware_find_node		linux_rpi_firmware_find_node
#define	rpi_firmware_get		linux_rpi_firmware_get
#define	rpi_firmware_put		linux_rpi_firmware_put
#define	rpi_firmware_property		linux_rpi_firmware_property
#define	rpi_firmware_clk_get_max_rate	linux_rpi_firmware_clk_get_max_rate

struct device_node *rpi_firmware_find_node(void);
struct rpi_firmware *rpi_firmware_get(struct device_node *);
void	rpi_firmware_put(struct rpi_firmware *);
int	rpi_firmware_property(struct rpi_firmware *, uint32_t, void *, size_t);
unsigned int rpi_firmware_clk_get_max_rate(struct rpi_firmware *,
	    unsigned int);

#endif	/* _SOC_BCM2835_RASPBERRYPI_FIRMWARE_H_ */
