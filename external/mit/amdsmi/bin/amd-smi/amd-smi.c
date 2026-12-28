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
 * amd-smi: what AMD's system management library knows of the GPUs.
 *
 * Reads only.  Each value comes from one of the library's calls, and one
 * that a call fails to give, or that the library marks as not there, is
 * N/A in the output, never left out.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>

#include <ctype.h>
#include <err.h>
#include <errno.h>
#include <getopt.h>
#include <inttypes.h>
#include <limits.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>

#include <amd_smi/amdsmi.h>

#define	SYSFS		"/sys"
#define	MAXGPUS		64

static bool json, verbose;

static amdsmi_processor_handle gpus[MAXGPUS];
static unsigned ngpus;

/*
 * Output: sections with values in them, as indented lines or as JSON.
 */
static unsigned depth;
static bool first;

static void
json_string(const char *s)
{

	putchar('"');
	for (; *s != '\0'; s++) {
		const unsigned char c = (unsigned char)*s;

		if (c == '"' || c == '\\')
			printf("\\%c", c);
		else if (c < 0x20 || c >= 0x7f)
			printf("\\u%04x", c);
		else
			putchar(c);
	}
	putchar('"');
}

/* Before each member of an object or array; key is NULL in an array.  */
static void
item(const char *key)
{
	const char *p;

	if (json) {
		printf("%s\n%*s", first ? "" : ",", (int)depth * 2, "");
		first = false;
		if (key != NULL) {
			json_string(key);
			printf(": ");
		}
		return;
	}
	printf("%*s", (int)depth * 4, "");
	for (p = key; p != NULL && *p != '\0'; p++)
		putchar(toupper((unsigned char)*p));
	if (key != NULL)
		putchar(':');
}

static void
opening(const char *key, char bracket)
{

	if (json) {
		if (depth > 0)
			item(key);
		putchar(bracket);
		first = true;
		depth++;
	} else if (key != NULL) {
		item(key);
		putchar('\n');
		depth++;
	}
}

static void
closing(const char *key, char bracket)
{

	if (json) {
		depth--;
		if (first)
			putchar(bracket);
		else
			printf("\n%*s%c", (int)depth * 2, "", bracket);
		first = false;
		if (depth == 0)
			putchar('\n');
	} else if (key != NULL)
		depth--;
}

static void
section(const char *key)
{

	opening(key, '{');
}

static void
section_end(void)
{

	closing("", '}');
}

/* A string, without blanks at its end; an empty one is N/A.  */
static void
put_string(const char *key, bool ok, const char *s)
{
	char buf[AMDSMI_MAX_STRING_LENGTH + 1];
	size_t n;

	n = ok ? strlcpy(buf, s, sizeof(buf)) : 0;
	n = MIN(n, sizeof(buf) - 1);
	while (n > 0 && isspace((unsigned char)buf[n - 1]))
		n--;
	buf[n] = '\0';
	if (n == 0)
		strlcpy(buf, "N/A", sizeof(buf));
	item(key);
	if (json)
		json_string(buf);
	else
		printf(" %s\n", buf);
}

static void __printflike(3, 4)
put_format(const char *key, bool ok, const char *fmt, ...)
{
	char buf[AMDSMI_MAX_STRING_LENGTH];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	put_string(key, ok, buf);
}

/* A number, with a unit unless that is NULL.  */
static void
put_double(const char *key, bool ok, double v, int digits, const char *unit)
{

	if (!ok) {
		put_string(key, false, NULL);
		return;
	}
	item(key);
	if (!json)
		printf(" %.*f%s%s\n", digits, v, unit != NULL ? " " : "",
		    unit != NULL ? unit : "");
	else if (unit == NULL)
		printf("%.*f", digits, v);
	else {
		printf("{\"value\": %.*f, \"unit\": ", digits, v);
		json_string(unit);
		putchar('}');
	}
}

static void
put_number(const char *key, bool ok, uint64_t v, const char *unit)
{

	if (!ok) {
		put_string(key, false, NULL);
		return;
	}
	item(key);
	if (!json)
		printf(" %" PRIu64 "%s%s\n", v, unit != NULL ? " " : "",
		    unit != NULL ? unit : "");
	else if (unit == NULL)
		printf("%" PRIu64, v);
	else {
		printf("{\"value\": %" PRIu64 ", \"unit\": ", v);
		json_string(unit);
		putchar('}');
	}
}

/*
 * The library's sign for a value that is not there is the greatest one
 * of the field's type.
 */
#define	KNOWN(v)	((v) != (__typeof__(v))-1)
#define	PUT(key, ok, v, unit)						      \
	put_number((key), (ok) && KNOWN(v), (v), (unit))

/* And of a type of 16 bits, where the value went through one.  */
#define	KNOWN16(v)	(KNOWN(v) && (v) != UINT16_MAX)
#define	PUT16(key, ok, v, unit)						      \
	put_number((key), (ok) && KNOWN16(v), (v), (unit))

static const char *
status_name(amdsmi_status_t status)
{
	const char *s;

	if (amdsmi_status_code_to_string(status, &s) != AMDSMI_STATUS_SUCCESS)
		return "unknown error";
	return s;
}

/* Whether a call gave a value; with -v, say which did not and why.  */
static bool
result(amdsmi_status_t status, const char *call)
{

	if (status == AMDSMI_STATUS_SUCCESS)
		return true;
	if (verbose)
		warnx("%.*s: %s", (int)strcspn(call, "("), call,
		    status_name(status));
	return false;
}
#define	ok(call)	result((call), #call)

static void
start(void)
{
	amdsmi_socket_handle *sockets;
	struct statvfs fs;
	amdsmi_status_t status;
	uint32_t i, n, nsockets = 0;

	/* Without it the library finds no GPU and does not tell why.  */
	if (statvfs(SYSFS, &fs) == -1 || strcmp(fs.f_fstypename, "sysfs") != 0)
		errx(EXIT_FAILURE, "sysfs is not mounted on %s: "
		    "see mount_sysfs(8)", SYSFS);

	status = amdsmi_init(AMDSMI_INIT_AMD_GPUS);
	if (status == AMDSMI_STATUS_DRIVER_NOT_LOADED)
		errx(EXIT_FAILURE, "no AMD GPU, or its driver is not loaded");
	if (status != AMDSMI_STATUS_SUCCESS)
		errx(EXIT_FAILURE, "%s", status_name(status));

	status = amdsmi_get_socket_handles(&nsockets, NULL);
	if (status != AMDSMI_STATUS_SUCCESS)
		errx(EXIT_FAILURE, "GPUs: %s", status_name(status));
	sockets = calloc(MAX(nsockets, 1), sizeof(sockets[0]));
	if (sockets == NULL)
		err(EXIT_FAILURE, NULL);
	status = amdsmi_get_socket_handles(&nsockets, sockets);
	if (status != AMDSMI_STATUS_SUCCESS)
		errx(EXIT_FAILURE, "GPUs: %s", status_name(status));
	for (i = 0; i < nsockets; i++) {
		n = MAXGPUS - ngpus;
		status = amdsmi_get_processor_handles(sockets[i], &n,
		    gpus + ngpus);
		if (status != AMDSMI_STATUS_SUCCESS)
			errx(EXIT_FAILURE, "GPUs: %s", status_name(status));
		ngpus += n;
	}
	free(sockets);
	if (ngpus == 0)
		errx(EXIT_FAILURE, "no AMD GPU, or its driver is not loaded");
}

static void
put_address(const char *key, amdsmi_processor_handle gpu)
{
	amdsmi_bdf_t bdf;
	const bool have = ok(amdsmi_get_gpu_device_bdf(gpu, &bdf));

	if (!have)
		bdf.as_uint = 0;
	put_format(key, have, "%04x:%02x:%02x.%u",
	    (unsigned)bdf.domain_number, (unsigned)bdf.bus_number,
	    (unsigned)bdf.device_number, (unsigned)bdf.function_number);
}

/*
 * amd-smi list
 */
static void
list(amdsmi_processor_handle gpu)
{
	amdsmi_enumeration_info_t e;
	amdsmi_kfd_info_t kfd;
	char uuid[AMDSMI_GPU_UUID_SIZE];
	unsigned len = sizeof(uuid);
	bool have;

	put_address("bdf", gpu);
	have = ok(amdsmi_get_gpu_device_uuid(gpu, &len, uuid));
	put_string("uuid", have, uuid);

	/* The numbers of an interface that is not there mean nothing.  */
	have = access("/dev/kfd", F_OK) == 0 &&
	    ok(amdsmi_get_gpu_kfd_info(gpu, &kfd));
	PUT("kfd_id", have, kfd.kfd_id, NULL);
	PUT("node_id", have, kfd.node_id, NULL);
	PUT("partition_id", have, kfd.current_partition_id, NULL);

	have = ok(amdsmi_get_gpu_enumeration_info(gpu, &e));
	put_format("card", have && KNOWN(e.drm_card), "card%" PRIu32,
	    e.drm_card);
	put_format("render", have && KNOWN(e.drm_render), "renderD%" PRIu32,
	    e.drm_render);
}

static const char *
vram_type(amdsmi_vram_type_t type)
{

	switch (type) {
	case AMDSMI_VRAM_TYPE_HBM:	return "HBM";
	case AMDSMI_VRAM_TYPE_HBM2:	return "HBM2";
	case AMDSMI_VRAM_TYPE_HBM2E:	return "HBM2E";
	case AMDSMI_VRAM_TYPE_HBM3:	return "HBM3";
	case AMDSMI_VRAM_TYPE_HBM3E:	return "HBM3E";
	case AMDSMI_VRAM_TYPE_DDR2:	return "DDR2";
	case AMDSMI_VRAM_TYPE_DDR3:	return "DDR3";
	case AMDSMI_VRAM_TYPE_DDR4:	return "DDR4";
	case AMDSMI_VRAM_TYPE_DDR5:	return "DDR5";
	case AMDSMI_VRAM_TYPE_GDDR1:	return "GDDR1";
	case AMDSMI_VRAM_TYPE_GDDR2:	return "GDDR2";
	case AMDSMI_VRAM_TYPE_GDDR3:	return "GDDR3";
	case AMDSMI_VRAM_TYPE_GDDR4:	return "GDDR4";
	case AMDSMI_VRAM_TYPE_GDDR5:	return "GDDR5";
	case AMDSMI_VRAM_TYPE_GDDR6:	return "GDDR6";
	case AMDSMI_VRAM_TYPE_GDDR7:	return "GDDR7";
	case AMDSMI_VRAM_TYPE_LPDDR4:	return "LPDDR4";
	case AMDSMI_VRAM_TYPE_LPDDR5:	return "LPDDR5";
	case AMDSMI_VRAM_TYPE_UNKNOWN:	break;
	}
	return "";
}

static const char *
slot_type(amdsmi_card_form_factor_t type)
{

	switch (type) {
	case AMDSMI_CARD_FORM_FACTOR_PCIE:	return "PCIe";
	case AMDSMI_CARD_FORM_FACTOR_OAM:	return "OAM";
	case AMDSMI_CARD_FORM_FACTOR_CEM:	return "CEM";
	case AMDSMI_CARD_FORM_FACTOR_UNKNOWN:	break;
	}
	return "";
}

static const char *
virtualization(amdsmi_virtualization_mode_t mode)
{

	switch (mode) {
	case AMDSMI_VIRTUALIZATION_MODE_BAREMETAL:	return "none";
	case AMDSMI_VIRTUALIZATION_MODE_HOST:		return "host";
	case AMDSMI_VIRTUALIZATION_MODE_GUEST:		return "guest";
	case AMDSMI_VIRTUALIZATION_MODE_PASSTHROUGH:	return "passthrough";
	case AMDSMI_VIRTUALIZATION_MODE_UNKNOWN:	break;
	}
	return "";
}

static const struct clock_name {
	const char		*name;
	amdsmi_clk_type_t	type;
} clocks[] = {
	{ "gfx",	AMDSMI_CLK_TYPE_GFX },
	{ "mem",	AMDSMI_CLK_TYPE_MEM },
	{ "soc",	AMDSMI_CLK_TYPE_SOC },
	{ "df",		AMDSMI_CLK_TYPE_DF },
	{ "dcef",	AMDSMI_CLK_TYPE_DCEF },
	{ "vclk0",	AMDSMI_CLK_TYPE_VCLK0 },
	{ "vclk1",	AMDSMI_CLK_TYPE_VCLK1 },
	{ "dclk0",	AMDSMI_CLK_TYPE_DCLK0 },
	{ "dclk1",	AMDSMI_CLK_TYPE_DCLK1 },
};

static const struct sensor {
	const char			*name;
	amdsmi_temperature_type_t	type;
} sensors[] = {
	{ "edge",	AMDSMI_TEMPERATURE_TYPE_EDGE },
	{ "hotspot",	AMDSMI_TEMPERATURE_TYPE_HOTSPOT },
	{ "mem",	AMDSMI_TEMPERATURE_TYPE_VRAM },
};

static const struct fw_name {
	const char		*name;
	amdsmi_fw_block_t	id;
} firmwares[] = {
#define	FW(_id)	{ #_id, AMDSMI_FW_ID_##_id }
	FW(SMU), FW(CP_CE), FW(CP_PFP), FW(CP_ME), FW(CP_MEC_JT1),
	FW(CP_MEC_JT2), FW(CP_MEC1), FW(CP_MEC2), FW(RLC), FW(SDMA0),
	FW(SDMA1), FW(SDMA2), FW(SDMA3), FW(SDMA4), FW(SDMA5), FW(SDMA6),
	FW(SDMA7), FW(VCN), FW(UVD), FW(VCE), FW(ISP), FW(DMCU_ERAM),
	FW(DMCU_ISR), FW(RLC_RESTORE_LIST_GPM_MEM),
	FW(RLC_RESTORE_LIST_SRM_MEM), FW(RLC_RESTORE_LIST_CNTL), FW(RLC_V),
	FW(MMSCH), FW(PSP_SYSDRV), FW(PSP_SOSDRV), FW(PSP_TOC), FW(PSP_KEYDB),
	FW(DFC), FW(PSP_SPL), FW(DRV_CAP), FW(MC), FW(PSP_BL), FW(CP_PM4),
	FW(RLC_P), FW(SEC_POLICY_STAGE2), FW(REG_ACCESS_WHITELIST),
	FW(IMU_DRAM), FW(IMU_IRAM), FW(SDMA_TH0), FW(SDMA_TH1), FW(CP_MES),
	FW(MES_KIQ), FW(MES_STACK), FW(MES_THREAD1), FW(MES_THREAD1_STACK),
	FW(RLX6), FW(RLX6_DRAM_BOOT), FW(RS64_ME), FW(RS64_ME_P0_DATA),
	FW(RS64_ME_P1_DATA), FW(RS64_PFP), FW(RS64_PFP_P0_DATA),
	FW(RS64_PFP_P1_DATA), FW(RS64_MEC), FW(RS64_MEC_P0_DATA),
	FW(RS64_MEC_P1_DATA), FW(RS64_MEC_P2_DATA), FW(RS64_MEC_P3_DATA),
	FW(PPTABLE), FW(PSP_SOC), FW(PSP_DBG), FW(PSP_INTF), FW(RLX6_CORE1),
	FW(RLX6_DRAM_BOOT_CORE1), FW(RLCV_LX7), FW(RLC_SAVE_RESTORE_LIST),
	FW(ASD), FW(TA_RAS), FW(TA_XGMI), FW(RLC_SRLG), FW(RLC_SRLS), FW(PM),
	FW(DMCU), FW(PLDM_BUNDLE),
#undef FW
};

static void
static_asic(amdsmi_processor_handle gpu)
{
	amdsmi_virtualization_mode_t mode;
	amdsmi_asic_info_t a;
	uint64_t gfx;
	bool have;

	section("asic");
	have = ok(amdsmi_get_gpu_asic_info(gpu, &a));
	put_string("market_name", have, a.market_name);
	put_string("vendor_name", have, a.vendor_name);
	put_format("vendor_id", have, "0x%04" PRIx32, a.vendor_id);
	put_format("device_id", have, "0x%04" PRIx64, a.device_id);
	put_format("subvendor_id", have, "0x%04" PRIx32, a.subvendor_id);
	put_format("subsystem_id", have, "0x%04" PRIx32, a.subsystem_id);
	put_format("rev_id", have, "0x%02" PRIx32, a.rev_id);
	put_string("asic_serial", have &&
	    strspn(a.asic_serial, "0x") != strlen(a.asic_serial),
	    a.asic_serial);
	PUT("oam_id", have, a.oam_id, NULL);
	PUT("compute_units", have, a.num_of_compute_units, NULL);
	/* As compilers write it: gfx and hexadecimal digits.  */
	gfx = a.target_graphics_version;
	put_format("target_graphics_version", have && KNOWN(gfx) && gfx != 0,
	    "gfx%" PRIx64, gfx);
	have = ok(amdsmi_get_gpu_virtualization_mode(gpu, &mode));
	put_string("virtualization", have, have ? virtualization(mode) : "");
	section_end();
}

static void
static_bus(amdsmi_processor_handle gpu)
{
	amdsmi_pcie_info_t p;
	int32_t numa;
	bool have;

	section("bus");
	put_address("bdf", gpu);
	have = ok(amdsmi_get_pcie_info(gpu, &p));
	PUT("max_pcie_width", have, p.pcie_static.max_pcie_width, NULL);
	put_double("max_pcie_speed", have &&
	    KNOWN(p.pcie_static.max_pcie_speed),
	    p.pcie_static.max_pcie_speed / 1000., 1, "GT/s");
	PUT("pcie_interface_version", have,
	    p.pcie_static.pcie_interface_version, NULL);
	put_string("slot_type", have,
	    have ? slot_type(p.pcie_static.slot_type) : "");
	have = ok(amdsmi_get_gpu_topo_numa_affinity(gpu, &numa));
	put_number("numa_node", have && numa >= 0, (uint64_t)numa, NULL);
	section_end();
}

static void
static_limit(amdsmi_processor_handle gpu)
{
	static const struct {
		const char			*name;
		amdsmi_temperature_metric_t	metric;
	} limits[] = {
		{ "slowdown",	AMDSMI_TEMP_CRITICAL },
		{ "shutdown",	AMDSMI_TEMP_EMERGENCY },
	};
	amdsmi_power_cap_info_t c;
	char key[64];
	int64_t t;
	unsigned i, j;
	bool have;

	section("limit");
	have = ok(amdsmi_get_power_cap_info(gpu, 0, &c));
#define	CAP(_key, _v)							      \
	put_double(_key, have && KNOWN(_v), (_v) / 1e6, 0, "W")
	CAP("power_cap", c.power_cap);
	CAP("default_power_cap", c.default_power_cap);
	CAP("min_power_cap", c.min_power_cap);
	CAP("max_power_cap", c.max_power_cap);
#undef	CAP
	for (i = 0; i < __arraycount(limits); i++) {
		for (j = 0; j < __arraycount(sensors); j++) {
			snprintf(key, sizeof(key), "%s_%s_temperature",
			    limits[i].name, sensors[j].name);
			have = ok(amdsmi_get_temp_metric(gpu, sensors[j].type,
			    limits[i].metric, &t));
			put_double(key, have, (double)t, 0, "C");
		}
	}
	section_end();
}

static void
static_clocks(amdsmi_processor_handle gpu)
{
	amdsmi_frequencies_t f;
	char key[32];
	unsigned i;
	uint32_t j;

	section("clock_levels");
	for (i = 0; i < __arraycount(clocks); i++) {
		if (!ok(amdsmi_get_clk_freq(gpu, clocks[i].type, &f)) ||
		    f.num_supported == 0) {
			put_string(clocks[i].name, false, NULL);
			continue;
		}
		section(clocks[i].name);
		for (j = 0; j < MIN(f.num_supported,
		    __arraycount(f.frequency)); j++) {
			snprintf(key, sizeof(key), "level_%" PRIu32, j);
			put_double(key, true, (double)f.frequency[j] / 1e6, 0,
			    "MHz");
		}
		section_end();
	}
	section_end();
}

static void
static_firmware(amdsmi_processor_handle gpu)
{
	amdsmi_fw_info_t *f;
	char name[32];
	unsigned i, j;
	bool have;

	f = calloc(1, sizeof(*f));
	if (f == NULL)
		err(EXIT_FAILURE, NULL);
	have = ok(amdsmi_get_fw_info(gpu, f));
	if (!have || f->num_fw_info == 0)
		put_string("firmware", false, NULL);
	else {
		section("firmware");
		for (i = 0; i < f->num_fw_info; i++) {
			snprintf(name, sizeof(name), "fw_%u",
			    (unsigned)f->fw_info_list[i].fw_id);
			for (j = 0; j < __arraycount(firmwares); j++) {
				if (firmwares[j].id == f->fw_info_list[i].fw_id)
					strlcpy(name, firmwares[j].name,
					    sizeof(name));
			}
			for (j = 0; name[j] != '\0'; j++)
				name[j] = (char)tolower((unsigned char)name[j]);
			put_format(name, KNOWN(f->fw_info_list[i].fw_version),
			    "0x%08" PRIx64, f->fw_info_list[i].fw_version);
		}
		section_end();
	}
	free(f);
}

/*
 * amd-smi static
 */
static void
statics(amdsmi_processor_handle gpu)
{
	amdsmi_vbios_info_t vbios;
	amdsmi_driver_info_t driver;
	amdsmi_board_info_t board;
	amdsmi_vram_info_t vram;
	amdsmi_gpu_cache_info_t cache;
	amdsmi_ras_feature_t ras;
	struct utsname un;
	char buf[AMDSMI_MAX_STRING_LENGTH], key[32];
	uint32_t i;
	bool have, have_uname;

	static_asic(gpu);
	static_bus(gpu);

	section("vbios");
	have = ok(amdsmi_get_gpu_vbios_info(gpu, &vbios));
	put_string("name", have, vbios.name);
	put_string("build_date", have, vbios.build_date);
	put_string("part_number", have, vbios.part_number);
	put_string("version", have, vbios.version);
	put_string("boot_firmware", have, vbios.boot_firmware);
	section_end();

	section("driver");
	have = ok(amdsmi_get_gpu_driver_info(gpu, &driver));
	put_string("name", have, driver.driver_name);
	/* A driver without a version of its own has the kernel's.  */
	if (access(SYSFS "/module/amdgpu/version", F_OK) == 0)
		put_string("version", have, driver.driver_version);
	else {
		have_uname = uname(&un) == 0;
		put_format("version", have_uname, "%s %s", un.sysname,
		    un.release);
	}
	put_string("date", have && strcmp(driver.driver_date, "0") != 0,
	    driver.driver_date);
	section_end();

	section("board");
	have = ok(amdsmi_get_gpu_board_info(gpu, &board));
	put_string("model_number", have, board.model_number);
	put_string("product_serial", have, board.product_serial);
	put_string("fru_id", have, board.fru_id);
	put_string("product_name", have, board.product_name);
	put_string("manufacturer_name", have, board.manufacturer_name);
	section_end();

	static_limit(gpu);

	section("vram");
	have = ok(amdsmi_get_gpu_vram_info(gpu, &vram));
	put_string("type", have, have ? vram_type(vram.vram_type) : "");
	put_string("vendor", have && strcasecmp(vram.vram_vendor, "UNKNOWN"),
	    vram.vram_vendor);
	PUT("size", have, vram.vram_size, "MB");
	PUT("bit_width", have, vram.vram_bit_width, "bit");
	PUT("max_bandwidth", have, vram.vram_max_bandwidth, "GB/s");
	section_end();

	have = ok(amdsmi_get_gpu_cache_info(gpu, &cache));
	if (!have || cache.num_cache_types == 0)
		put_string("cache", false, NULL);
	else {
		section("cache");
		for (i = 0; i < MIN(cache.num_cache_types,
		    __arraycount(cache.cache)); i++) {
			snprintf(key, sizeof(key), "cache_%" PRIu32, i);
			section(key);
			PUT("level", true, cache.cache[i].cache_level, NULL);
			PUT("size", true, cache.cache[i].cache_size, "KB");
			PUT("instances", true,
			    cache.cache[i].num_cache_instance, NULL);
			PUT("compute_units_shared", true,
			    cache.cache[i].max_num_cu_shared, NULL);
			section_end();
		}
		section_end();
	}

	section("partition");
	have = ok(amdsmi_get_gpu_compute_partition(gpu, buf, sizeof(buf)));
	put_string("compute", have, buf);
	have = ok(amdsmi_get_gpu_memory_partition(gpu, buf, sizeof(buf)));
	put_string("memory", have, buf);
	section_end();

	section("ras");
	have = ok(amdsmi_get_gpu_ras_feature_info(gpu, &ras));
	put_format("eeprom_version", have && KNOWN(ras.ras_eeprom_version) &&
	    ras.ras_eeprom_version != 0, "0x%" PRIx32, ras.ras_eeprom_version);
	section_end();

	static_clocks(gpu);
	static_firmware(gpu);
}

static const char *
perf_level(amdsmi_dev_perf_level_t level)
{

	switch (level) {
	case AMDSMI_DEV_PERF_LEVEL_AUTO:		return "auto";
	case AMDSMI_DEV_PERF_LEVEL_LOW:			return "low";
	case AMDSMI_DEV_PERF_LEVEL_HIGH:		return "high";
	case AMDSMI_DEV_PERF_LEVEL_MANUAL:		return "manual";
	case AMDSMI_DEV_PERF_LEVEL_STABLE_STD:	return "stable standard";
	case AMDSMI_DEV_PERF_LEVEL_STABLE_PEAK:		return "stable peak";
	case AMDSMI_DEV_PERF_LEVEL_STABLE_MIN_MCLK:
		return "stable, least memory clock";
	case AMDSMI_DEV_PERF_LEVEL_STABLE_MIN_SCLK:
		return "stable, least shader clock";
	case AMDSMI_DEV_PERF_LEVEL_DETERMINISM:		return "determinism";
	case AMDSMI_DEV_PERF_LEVEL_UNKNOWN:		break;
	}
	return "";
}

/* Whether a block of the GPU counts errors.  */
static bool
has_ecc(amdsmi_processor_handle gpu)
{
	amdsmi_ras_err_state_t state;
	uint64_t block;

	for (block = AMDSMI_GPU_BLOCK_FIRST; block <= AMDSMI_GPU_BLOCK_LAST;
	    block <<= 1) {
		if (amdsmi_get_gpu_ras_block_features_enabled(gpu,
		    (amdsmi_gpu_block_t)block, &state) ==
		    AMDSMI_STATUS_SUCCESS &&
		    state == AMDSMI_RAS_ERR_STATE_ENABLED)
			return true;
	}
	return false;
}

/*
 * amd-smi metric
 */
static void
metric(amdsmi_processor_handle gpu)
{
	amdsmi_engine_usage_t usage;
	amdsmi_power_info_t power;
	amdsmi_clk_info_t clk;
	amdsmi_pcie_info_t pcie;
	amdsmi_error_count_t ecc;
	amdsmi_dev_perf_level_t level;
	static const struct {
		const char		*name;
		amdsmi_memory_type_t	type;
	} memories[] = {
		{ "vram",		AMDSMI_MEM_TYPE_VRAM },
		{ "visible_vram",	AMDSMI_MEM_TYPE_VIS_VRAM },
		{ "gtt",		AMDSMI_MEM_TYPE_GTT },
	};
	uint64_t energy, total, used, timestamp;
	int64_t speed, t;
	uint32_t od;
	float resolution;
	unsigned i;
	char key[32];
	bool have, have_total;

	section("usage");
	have = ok(amdsmi_get_gpu_activity(gpu, &usage));
	PUT16("gfx_activity", have, usage.gfx_activity, "%");
	PUT16("umc_activity", have, usage.umc_activity, "%");
	PUT16("mm_activity", have, usage.mm_activity, "%");
	section_end();

	section("power");
	have = ok(amdsmi_get_power_info(gpu, &power));
	PUT16("socket_power", have &&
	    KNOWN((uint32_t)power.socket_power), power.socket_power, "W");
#define	VOLT(_key, _v)							      \
	PUT16(_key, have && KNOWN((uint32_t)(_v)), _v, "mV")
	VOLT("gfx_voltage", power.gfx_voltage);
	VOLT("soc_voltage", power.soc_voltage);
	VOLT("mem_voltage", power.mem_voltage);
#undef	VOLT
	have = ok(amdsmi_get_energy_count(gpu, &energy, &resolution,
	    &timestamp));
	put_double("total_energy", have && KNOWN(energy),
	    (double)energy * (double)resolution / 1e6, 3, "J");
	section_end();

	section("clock");
	for (i = 0; i < __arraycount(clocks); i++) {
		have = ok(amdsmi_get_clock_info(gpu, clocks[i].type, &clk));
		section(clocks[i].name);
		PUT16("clk", have, clk.clk, "MHz");
		PUT16("min_clk", have, clk.min_clk, "MHz");
		PUT16("max_clk", have, clk.max_clk, "MHz");
		section_end();
	}
	section_end();

	section("temperature");
	for (i = 0; i < __arraycount(sensors); i++) {
		have = ok(amdsmi_get_temp_metric(gpu, sensors[i].type,
		    AMDSMI_TEMP_CURRENT, &t));
		put_double(sensors[i].name, have, (double)t, 0, "C");
	}
	section_end();

	section("pcie");
	have = ok(amdsmi_get_pcie_info(gpu, &pcie));
	PUT("width", have, pcie.pcie_metric.pcie_width, NULL);
	put_double("speed", have && KNOWN(pcie.pcie_metric.pcie_speed),
	    pcie.pcie_metric.pcie_speed / 1000., 1, "GT/s");
	PUT("bandwidth", have, pcie.pcie_metric.pcie_bandwidth, "Mb/s");
	PUT("replay_count", have, pcie.pcie_metric.pcie_replay_count, NULL);
	PUT("l0_to_recovery_count", have,
	    pcie.pcie_metric.pcie_l0_to_recovery_count, NULL);
	PUT("nak_sent_count", have, pcie.pcie_metric.pcie_nak_sent_count,
	    NULL);
	PUT("nak_received_count", have,
	    pcie.pcie_metric.pcie_nak_received_count, NULL);
	section_end();

	section("ecc");
	/* The library adds to what is there, and 0 is no count.  */
	memset(&ecc, 0, sizeof(ecc));
	have = has_ecc(gpu) && ok(amdsmi_get_gpu_total_ecc_count(gpu, &ecc));
	PUT("correctable_count", have, ecc.correctable_count, NULL);
	PUT("uncorrectable_count", have, ecc.uncorrectable_count, NULL);
	PUT("deferred_count", have, ecc.deferred_count, NULL);
	section_end();

	section("fan");
	have = ok(amdsmi_get_gpu_fan_rpms(gpu, 0, &speed));
	put_number("rpm", have && speed >= 0, (uint64_t)speed, "RPM");
	have = ok(amdsmi_get_gpu_fan_speed(gpu, 0, &speed));
	put_double("speed", have && speed >= 0,
	    (double)speed * 100 / AMDSMI_MAX_FAN_SPEED, 0, "%");
	section_end();

	have = ok(amdsmi_get_gpu_perf_level(gpu, &level));
	put_string("perf_level", have, have ? perf_level(level) : "");
	have = ok(amdsmi_get_gpu_overdrive_level(gpu, &od));
	PUT("overdrive", have, od, "%");
	have = ok(amdsmi_get_gpu_mem_overdrive_level(gpu, &od));
	PUT("mem_overdrive", have, od, "%");

	section("mem_usage");
	for (i = 0; i < __arraycount(memories); i++) {
		have_total = ok(amdsmi_get_gpu_memory_total(gpu,
		    memories[i].type, &total));
		have = ok(amdsmi_get_gpu_memory_usage(gpu, memories[i].type,
		    &used));
		snprintf(key, sizeof(key), "total_%s", memories[i].name);
		put_double(key, have_total, (double)total / 1048576, 0, "MB");
		snprintf(key, sizeof(key), "used_%s", memories[i].name);
		put_double(key, have, (double)used / 1048576, 0, "MB");
	}
	section_end();
}

/*
 * amd-smi process: the library lists the processes that compute with a
 * GPU through /dev/kfd, and knows of no others.
 */
static void
process(amdsmi_processor_handle gpu)
{
	amdsmi_proc_info_t *procs = NULL;
	amdsmi_status_t status = AMDSMI_STATUS_NOT_SUPPORTED;
	uint32_t i, n = 0, room;

	if (access("/dev/kfd", F_OK) == 0) {
		status = amdsmi_get_gpu_process_list(gpu, &n, NULL);
		while (n > 0 && (status == AMDSMI_STATUS_SUCCESS ||
		    status == AMDSMI_STATUS_OUT_OF_RESOURCES)) {
			/* More may have come in the meantime.  */
			room = n += 16;
			free(procs);
			procs = calloc(room, sizeof(*procs));
			if (procs == NULL)
				err(EXIT_FAILURE, NULL);
			status = amdsmi_get_gpu_process_list(gpu, &n, procs);
			n = MIN(n, room);
			if (status != AMDSMI_STATUS_OUT_OF_RESOURCES)
				break;
		}
	}
	if (status != AMDSMI_STATUS_SUCCESS) {
		put_string("processes", false, NULL);
		free(procs);
		return;
	}
	opening("processes", '[');
	for (i = 0; i < n; i++) {
		if (json)
			opening(NULL, '{');
		put_string("name", true, procs[i].name);
		put_number("pid", true, procs[i].pid, NULL);
		section("memory_usage");
		put_number("gtt", true, procs[i].memory_usage.gtt_mem, "B");
		put_number("cpu", true, procs[i].memory_usage.cpu_mem, "B");
		put_number("vram", true, procs[i].memory_usage.vram_mem, "B");
		section_end();
		section("engine_usage");
		put_number("gfx", true, procs[i].engine_usage.gfx, "ns");
		put_number("enc", true, procs[i].engine_usage.enc, "ns");
		section_end();
		PUT("cu_occupancy", true, procs[i].cu_occupancy, NULL);
		if (json)
			closing(NULL, '}');
	}
	closing("processes", ']');
	free(procs);
}

/* The most common command: a line for each GPU.  */
struct reading {
	bool		ok;
	uint64_t	v;
};

static struct reading
reading(bool have, uint64_t v)
{

	return (struct reading){ .ok = have, .v = have ? v : 0 };
}

static void
column(int width, struct reading r, const char *unit)
{
	char buf[32];

	if (r.ok)
		snprintf(buf, sizeof(buf), "%" PRIu64 "%s%s", r.v,
		    unit[0] == '%' ? "" : " ", unit);
	else
		strlcpy(buf, "N/A", sizeof(buf));
	printf("%*s", width, buf);
}

static void
monitor(unsigned id, amdsmi_processor_handle gpu)
{
	amdsmi_engine_usage_t usage;
	amdsmi_power_info_t power;
	amdsmi_clk_info_t clk;
	struct reading watts, temp, memtemp, gfx, mem, mm, gclk, mclk;
	struct reading used, total;
	uint64_t v;
	int64_t t;
	bool have;

	have = ok(amdsmi_get_power_info(gpu, &power));
	watts = reading(have && KNOWN((uint32_t)power.socket_power) &&
	    KNOWN16(power.socket_power), power.socket_power);
	have = ok(amdsmi_get_temp_metric(gpu, AMDSMI_TEMPERATURE_TYPE_EDGE,
	    AMDSMI_TEMP_CURRENT, &t));
	if (!have)
		have = ok(amdsmi_get_temp_metric(gpu,
		    AMDSMI_TEMPERATURE_TYPE_HOTSPOT, AMDSMI_TEMP_CURRENT, &t));
	temp = reading(have && t >= 0, (uint64_t)t);
	have = ok(amdsmi_get_temp_metric(gpu, AMDSMI_TEMPERATURE_TYPE_VRAM,
	    AMDSMI_TEMP_CURRENT, &t));
	memtemp = reading(have && t >= 0, (uint64_t)t);
	have = ok(amdsmi_get_gpu_activity(gpu, &usage));
	gfx = reading(have && KNOWN16(usage.gfx_activity), usage.gfx_activity);
	mem = reading(have && KNOWN16(usage.umc_activity), usage.umc_activity);
	mm = reading(have && KNOWN16(usage.mm_activity), usage.mm_activity);
	have = ok(amdsmi_get_clock_info(gpu, AMDSMI_CLK_TYPE_GFX, &clk));
	gclk = reading(have && KNOWN16(clk.clk), clk.clk);
	have = ok(amdsmi_get_clock_info(gpu, AMDSMI_CLK_TYPE_MEM, &clk));
	mclk = reading(have && KNOWN16(clk.clk), clk.clk);
	have = ok(amdsmi_get_gpu_memory_usage(gpu, AMDSMI_MEM_TYPE_VRAM, &v));
	used = reading(have, v / 1048576);
	have = ok(amdsmi_get_gpu_memory_total(gpu, AMDSMI_MEM_TYPE_VRAM, &v));
	total = reading(have, v / 1048576);

	if (json) {
		put_number("power", watts.ok, watts.v, "W");
		put_number("gpu_temperature", temp.ok, temp.v, "C");
		put_number("mem_temperature", memtemp.ok, memtemp.v, "C");
		put_number("gfx_activity", gfx.ok, gfx.v, "%");
		put_number("gfx_clock", gclk.ok, gclk.v, "MHz");
		put_number("mem_activity", mem.ok, mem.v, "%");
		put_number("mem_clock", mclk.ok, mclk.v, "MHz");
		put_number("mm_activity", mm.ok, mm.v, "%");
		put_number("vram_used", used.ok, used.v, "MB");
		put_number("vram_total", total.ok, total.v, "MB");
		return;
	}
	printf("%3u", id);
	column(7, watts, "W");
	column(7, temp, "C");
	column(7, memtemp, "C");
	column(6, gfx, "%");
	column(10, gclk, "MHz");
	column(6, mem, "%");
	column(10, mclk, "MHz");
	column(6, mm, "%");
	column(11, used, "MB");
	column(11, total, "MB");
	putchar('\n');
}

static void __dead
usage(void)
{

	fprintf(stderr,
	    "usage: %s list | static | metric | process [-jv] [-g gpu]\n"
	    "       %s monitor [-jv] [-g gpu] [-w seconds] [-n count]\n",
	    getprogname(), getprogname());
	exit(EXIT_FAILURE);
}

static unsigned
number(const char *s, const char *what, unsigned min, unsigned max)
{
	int e;
	const intmax_t v = strtoi(s, NULL, 10, min, max, &e);

	if (e)
		errc(EXIT_FAILURE, e, "%s `%s'", what, s);
	return (unsigned)v;
}

int
main(int argc, char **argv)
{
	static const struct option options[] = {
		{ "count",	required_argument,	NULL, 'n' },
		{ "gpu",	required_argument,	NULL, 'g' },
		{ "json",	no_argument,		NULL, 'j' },
		{ "verbose",	no_argument,		NULL, 'v' },
		{ "watch",	required_argument,	NULL, 'w' },
		{ NULL,		0,			NULL, 0 },
	};
	static const struct {
		const char	*name;
		void		(*print)(amdsmi_processor_handle);
	} commands[] = {
		{ "list",	list },
		{ "static",	statics },
		{ "metric",	metric },
		{ "process",	process },
		{ "monitor",	NULL },
	};
	unsigned c, i, seconds = 0, count = 0, round;
	unsigned only = UINT_MAX;
	const char *command;
	bool monitoring;
	int ch;

	setprogname(argv[0]);
	if (argc < 2 || argv[1][0] == '-')
		usage();
	command = argv[1];
	for (c = 0; c < __arraycount(commands); c++) {
		if (strcmp(command, commands[c].name) == 0)
			break;
	}
	if (c == __arraycount(commands)) {
		warnx("no command `%s'", command);
		usage();
	}
	monitoring = commands[c].print == NULL;
	argc--;
	argv++;
	while ((ch = getopt_long(argc, argv, "g:jn:vw:", options, NULL)) != -1) {
		switch (ch) {
		case 'g':
			only = number(optarg, "GPU", 0, MAXGPUS - 1);
			break;
		case 'j':
			json = true;
			break;
		case 'n':
			if (!monitoring)
				usage();
			count = number(optarg, "count", 1, UINT_MAX);
			break;
		case 'v':
			verbose = true;
			break;
		case 'w':
			if (!monitoring)
				usage();
			seconds = number(optarg, "seconds", 1, 86400);
			break;
		default:
			usage();
		}
	}
	if (optind != argc)
		usage();
	/* Once, unless told how often or for how long.  */
	if (count == 0 && seconds == 0)
		count = 1;
	if (seconds == 0)
		seconds = 1;

	start();
	if (only != UINT_MAX && only >= ngpus)
		errx(EXIT_FAILURE, "no GPU %u: there %s %u", only,
		    ngpus == 1 ? "is" : "are", ngpus);

	if (monitoring && !json)
		printf("%3s%7s%7s%7s%6s%10s%6s%10s%6s%11s%11s\n", "GPU",
		    "POWER", "GPU_T", "MEM_T", "GFX%", "GFX_CLK", "MEM%",
		    "MEM_CLK", "MM%", "VRAM_USED", "VRAM_TOTAL");
	for (round = 0; count == 0 || round < count; round++) {
		if (round > 0)
			sleep(seconds);
		opening(NULL, '[');
		for (i = 0; i < ngpus; i++) {
			if (only != UINT_MAX && only != i)
				continue;
			if (monitoring && !json) {
				monitor(i, gpus[i]);
				continue;
			}
			if (json)
				opening(NULL, '{');
			put_number("gpu", true, i, NULL);
			if (!json)
				depth++;
			if (monitoring)
				monitor(i, gpus[i]);
			else
				commands[c].print(gpus[i]);
			if (json)
				closing(NULL, '}');
			else
				depth--;
		}
		closing(NULL, ']');
		if (fflush(stdout) == EOF)
			err(EXIT_FAILURE, "stdout");
	}
	if (monitoring || strcmp(command, "process") != 0)
		goto out;
	if (access("/dev/kfd", F_OK) == -1)
		warnx("processes are known only through /dev/kfd, "
		    "which is not there");
out:
	amdsmi_shut_down();
	return EXIT_SUCCESS;
}
