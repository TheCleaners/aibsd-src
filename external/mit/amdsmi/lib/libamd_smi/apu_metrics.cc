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

/*
 * The metrics of processors with graphics.
 *
 * The driver gives the state of a GPU as a table in the file gpu_metrics,
 * and the library reads the tables of cards (format 1), but not those of
 * processors with graphics (formats 2 and 3), for which it has nothing
 * to say of clocks, power or activity.  amd_smi.cc calls the function
 * here for the table instead (see the Makefile).  It takes the clocks
 * from the table, and what the driver gives in files of their own from
 * those: they have units that do not depend on the format, and power
 * there is not cut to the 16 bits of a table's field, 65 W.
 */

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>

#include "rocm_smi/rocm_smi.h"

extern "C" rsmi_status_t	amdsmi_gpu_metrics_info_get(uint32_t,
				    rsmi_gpu_metrics_t *);

namespace {

/* Where a format has its clocks: bytes from the table's start.  */
struct clock_offsets {
	uint8_t	format, content_first, content_last;
	uint8_t	gfx, soc, mem, vclk, dclk;
	uint8_t	averages;	/* so far before these, or 0 */
};

constexpr uint8_t none = 0;

const clock_offsets formats[] = {
	/* The current clocks; some processors give only the averages.  */
	{ 2, 0, 0,	80, 82, 84, 88, 90,	12 },
	{ 2, 1, 4,	76, 78, 80, 84, 86,	12 },
	/* Averages over a short time; it has no others.  */
	{ 3, 0, 0,	174, 176, 186, 184, none, 0 },
};

std::string
device_file(uint32_t gpu, const char *name)
{
	uint64_t id;
	char buf[128];

	if (rsmi_dev_pci_id_get(gpu, &id) != RSMI_STATUS_SUCCESS)
		return "";
	snprintf(buf, sizeof(buf),
	    "/sys/bus/pci/devices/%04x:%02x:%02x.%u/%s",
	    static_cast<unsigned>(id >> 32),
	    static_cast<unsigned>(id >> 8 & 0xff),
	    static_cast<unsigned>(id >> 3 & 0x1f),
	    static_cast<unsigned>(id & 7), name);
	return buf;
}

/* The number at the start of a file, times scale.  */
void
read_number(uint32_t gpu, const char *name, double scale, uint16_t *valuep)
{
	std::ifstream file(device_file(gpu, name));
	double v;

	if (file >> v && v >= 0 && v * scale < UINT16_MAX)
		*valuep = static_cast<uint16_t>(v * scale);
}

}	/* namespace */

rsmi_status_t
amdsmi_gpu_metrics_info_get(uint32_t gpu, rsmi_gpu_metrics_t *m)
{
	const clock_offsets *f = nullptr;
	metrics_table_header_t header;
	RSMI_POWER_TYPE type;
	uint64_t microwatts;
	uint32_t percent;
	int64_t v;
	char table[512];

	std::ifstream file(device_file(gpu, "gpu_metrics"), std::ios::binary);
	file.read(table, sizeof(table));
	const size_t size = static_cast<size_t>(file.gcount());
	if (size >= sizeof(header)) {
		memcpy(&header, table, sizeof(header));
		for (const auto &i : formats) {
			if (i.format == header.format_revision &&
			    i.content_first <= header.content_revision &&
			    i.content_last >= header.content_revision)
				f = &i;
		}
	}
	if (f == nullptr || m == nullptr)
		return rsmi_dev_gpu_metrics_info_get(gpu, m);

	/* All ones is the library's sign for what is not known.  */
	memset(static_cast<void *>(m), 0xff, sizeof(*m));
	m->common_header = header;

	const auto clock = [&](uint8_t offset, uint16_t *valuep) {
		if (offset == none || offset + sizeof(*valuep) > size)
			return;
		memcpy(valuep, table + offset, sizeof(*valuep));
		if (*valuep == UINT16_MAX)
			memcpy(valuep, table + offset - f->averages,
			    sizeof(*valuep));
	};
	clock(f->gfx, &m->current_gfxclk);
	clock(f->soc, &m->current_socclk);
	clock(f->mem, &m->current_uclk);
	clock(f->vclk, &m->current_vclk0);
	clock(f->dclk, &m->current_dclk0);

	if (rsmi_dev_busy_percent_get(gpu, &percent) == RSMI_STATUS_SUCCESS)
		m->average_gfx_activity = static_cast<uint16_t>(percent);
	read_number(gpu, "mem_busy_percent", 1, &m->average_umc_activity);
	read_number(gpu, "vcn_busy_percent", 1, &m->average_mm_activity);
	if (rsmi_dev_power_get(gpu, &microwatts, &type) ==
	    RSMI_STATUS_SUCCESS)
		m->current_socket_power =
		    static_cast<uint16_t>((microwatts + 500000) / 1000000);
	if (rsmi_dev_volt_metric_get(gpu, RSMI_VOLT_TYPE_VDDGFX,
	    RSMI_VOLT_CURRENT, &v) == RSMI_STATUS_SUCCESS)
		m->voltage_gfx = static_cast<uint16_t>(v);
	read_number(gpu, "current_link_width", 1, &m->pcie_link_width);
	read_number(gpu, "current_link_speed", 10, &m->pcie_link_speed);
	return RSMI_STATUS_SUCCESS;
}
