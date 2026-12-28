/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * What NVIDIA's NVSwitch library, a part of the core, asks of
 * linux_nvswitch.c, which is not built.  The library is entered only
 * from there, so none of these can be reached.
 */
#define	NVSWITCH_STUB(name)						      \
void stub_##name(void) __asm(#name);					      \
void									      \
stub_##name(void)							      \
{									      \
	panic("nvidia: %s: no NVSwitch support", #name);		      \
}

NVSWITCH_STUB(nvswitch_os_acquire_fabric_mgmt_cap)
NVSWITCH_STUB(nvswitch_os_add_client_event)
NVSWITCH_STUB(nvswitch_os_alloc_contig_memory)
NVSWITCH_STUB(nvswitch_os_assert_log)
NVSWITCH_STUB(nvswitch_os_free)
NVSWITCH_STUB(nvswitch_os_free_contig_memory)
NVSWITCH_STUB(nvswitch_os_get_os_version)
NVSWITCH_STUB(nvswitch_os_get_pid)
NVSWITCH_STUB(nvswitch_os_get_platform_time)
NVSWITCH_STUB(nvswitch_os_get_platform_time_epoch)
NVSWITCH_STUB(nvswitch_os_get_supported_register_events_params)
NVSWITCH_STUB(nvswitch_os_is_admin)
NVSWITCH_STUB(nvswitch_os_is_fabric_manager)
NVSWITCH_STUB(nvswitch_os_is_uuid_in_blacklist)
NVSWITCH_STUB(nvswitch_os_malloc_trace)
NVSWITCH_STUB(nvswitch_os_map_dma_region)
NVSWITCH_STUB(nvswitch_os_mem_read32)
NVSWITCH_STUB(nvswitch_os_mem_write32)
NVSWITCH_STUB(nvswitch_os_memcpy)
NVSWITCH_STUB(nvswitch_os_memset)
NVSWITCH_STUB(nvswitch_os_notify_client_event)
NVSWITCH_STUB(nvswitch_os_override_platform)
NVSWITCH_STUB(nvswitch_os_print)
NVSWITCH_STUB(nvswitch_os_read_registry_dword)
NVSWITCH_STUB(nvswitch_os_remove_client_event)
NVSWITCH_STUB(nvswitch_os_report_error)
NVSWITCH_STUB(nvswitch_os_set_dma_mask)
NVSWITCH_STUB(nvswitch_os_sleep)
NVSWITCH_STUB(nvswitch_os_snprintf)
NVSWITCH_STUB(nvswitch_os_strlen)
NVSWITCH_STUB(nvswitch_os_strncmp)
NVSWITCH_STUB(nvswitch_os_sync_dma_region_for_cpu)
NVSWITCH_STUB(nvswitch_os_sync_dma_region_for_device)
NVSWITCH_STUB(nvswitch_os_unmap_dma_region)
NVSWITCH_STUB(nvswitch_os_vsnprintf)
