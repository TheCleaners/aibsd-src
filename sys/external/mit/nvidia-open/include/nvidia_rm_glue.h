/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * For NVIDIA's interface to the kernel (kernel-open/nvidia and
 * kernel-open/nvidia-modeset), beyond nvidia_glue.h.
 */
#ifndef NVIDIA_RM_GLUE_H
#define	NVIDIA_RM_GLUE_H

#include "nvidia_glue.h"
#include <linux/kthread.h>
#include <linux/suspend.h>
#include <linux/freezer.h>
#include <linux/fs.h>
#include <dev/pci/pcireg.h>
#include <dev/pci/ppbreg.h>
/* PCI configuration space: Linux's names */
#define PCIBIOS_SUCCESSFUL 0
#define PCI_CAP_LIST_ID 0
#define PCI_CAP_LIST_NEXT 1
#define PCI_CAPABILITY_LIST 0x34
#define PCI_STATUS 0x06
#define PCI_STATUS_CAP_LIST 0x10
#define PCI_HEADER_TYPE_NORMAL 0
#define PCI_HEADER_TYPE_BRIDGE 1
#ifndef PCI_CAP_ID_MSI
#define PCI_CAP_ID_MSI 0x05
#endif
#define PCI_CAP_ID_MSIX 0x11
#define PCI_BASE_ADDRESS_SPACE 0x01
#define PCI_BASE_ADDRESS_SPACE_MEMORY 0x00
#define PCI_BASE_ADDRESS_MEM_PREFETCH 0x08
#define PCI_BASE_ADDRESS_MEM_MASK (~0x0fUL)
#define PCI_EXP_DEVCAP2_ATOMIC_COMP128 0x200
#ifndef PCI_EXP_DEVCTL2
#define PCI_EXP_DEVCTL2 40
#endif
#define PCI_EXP_DEVCTL2_ATOMIC_REQ 0x40
#define pci_bus_address(pdev, bar) ((dma_addr_t)pci_resource_start((pdev), (bar)))
#define request_mem_region(s, n, name) ((void *)1)	/* autoconf owns the device */
#define release_mem_region(s, n) ((void)0)
void pci_stop_and_remove_bus_device(struct pci_dev *);
/* DMA */
#define dma_map_single(d, p, n, dir) dma_map_page_attrs((d), glue_virt_to_page(p), (uintptr_t)(p) & PAGE_MASK_GLUE, (n), (dir), 0)
#define dma_unmap_single(d, a, n, dir) dma_unmap_page_attrs((d), (a), (n), (dir), 0)
#define PAGE_MASK_GLUE ((uintptr_t)4095)
struct page *glue_virt_to_page(const void *);
struct dma_map_ops { void *map_resource, *map_phys; };
/* physical memory: one node, one zone */
#define managed_zone(z) ((z) == (z) && zone_id == 0)
#define zone_end_pfn(z) node_end_pfn(0)
int glue_pci_hdr_type(struct pci_dev *);
#undef do_div
#define do_div(n, base) ({ unsigned _r = (n) % (base); (n) /= (base); _r; })
#define __PAGE_KERNEL_NOCACHE 0
#include <linux/nodemask.h>
#define for_each_node_state(n, s) for_each_node_mask((n), node_online_map)
#define virt_to_phys(p) glue_virt_to_phys(p)
#undef __pa
#define __pa(p) glue_virt_to_phys((const void *)(uintptr_t)(p))
phys_addr_t glue_virt_to_phys(const void *);
bool pfn_valid(unsigned long);
#ifndef _PAGE_RW
#define _PAGE_RW 0x2UL
#endif
#define PAGE_KERNEL_NOENC PAGE_KERNEL
#ifndef PAGE_KERNEL_NOCACHE
#define PAGE_KERNEL_NOCACHE PAGE_KERNEL_IO
#endif
#define NV_PAGE_KERNEL_NOCACHE_NOENC PAGE_KERNEL_NOCACHE
/* the rest */
/* Device mappings of the caller as RM memory (os_lookup_user_io_memory): left out */
#undef find_vma_intersection
#define find_vma_intersection(mm, s, e) ((struct vm_area_struct *)NULL)
unsigned long simple_strtoul(const char *, char **, unsigned);
#define KERN_DEFAULT ""

#undef VM_NORESERVE
#define VM_NORESERVE 0
#define LOGLEVEL_ALERT 1
#define LOGLEVEL_CRIT 2
#define LOGLEVEL_ERR 3
#define LOGLEVEL_WARNING 4
#define LOGLEVEL_NOTICE 5
#define LOGLEVEL_INFO 6
#define LOGLEVEL_DEBUG 7
#define PAGE_OFFSET 0UL
#define X86_EFLAGS_IF 0x200UL
#define compound_head(p) (p)
#define compound_order(p) 0
#define PFN_PHYS(p) ((phys_addr_t)(p) << 12)
#define wait_for_random_bytes() 0
#define get_task_pid(t, type) glue_get_task_pid(t)
struct pid *glue_get_task_pid(struct task_struct *);
#define IRQ_RETVAL(x) ((x) ? IRQ_HANDLED : IRQ_NONE)
#include <sys/ioccom.h>
#define _IOC_NR(c) ((c) & 0xff)
#define _IOC_TYPE(c) (((c) >> 8) & 0xff)
#define _IOC_SIZE(c) IOCPARM_LEN(c)
#define _IOC_DIR(c) ((((c) & IOC_IN) ? 1 : 0) | (((c) & IOC_OUT) ? 2 : 0))
#define _IOC_WRITE 1
#define _IOC_READ 2
#include <x86/cpufunc.h>
#define native_cpuid(a, b, c, d) do { u_int _d[4]; x86_cpuid2(*(a), *(c), _d); *(a) = _d[0]; *(b) = _d[1]; *(c) = _d[2]; *(d) = _d[3]; } while (0)
unsigned char glue_iterate_files(int (*)(const void *, struct file *, unsigned), void *);
#include <sys/kauth.h>
#undef __kuid_val
#define __kuid_val(x) kauth_cred_geteuid(kauth_cred_get())
static inline void ktime_get_real_ts64(struct timespec *ts) { nanotime(ts); }
#define jiffies_to_timespec64(j, ts) nanouptime(ts)	/* finer than asked for */
static inline s64 timespec64_to_ns(const struct timespec *ts) { return (s64)ts->tv_sec * 1000000000 + ts->tv_nsec; }
#define task_lock(t) ((void)0)
#define task_unlock(t) ((void)0)
#undef MODULE_ALIAS_CHARDEV_MAJOR
#define MODULE_ALIAS_CHARDEV_MAJOR(x) struct glue_unused
#ifndef GLUE_MSIX
#define GLUE_MSIX
struct msix_entry { u32 vector; u16 entry; };
int pci_enable_msix_range(struct pci_dev *, struct msix_entry *, int, int);
#define pci_disable_msix(p) pci_free_irq_vectors(p)
#ifndef PCI_MSIX_FLAGS
#define PCI_MSIX_FLAGS 2

#endif
#endif
#ifndef PCI_MSIX_FLAGS_QSIZE
#define PCI_MSIX_FLAGS_QSIZE 0x7ff
#endif
#ifndef GLUE_PCIH
#define GLUE_PCIH
/* NVIDIA's OS layer keeps devices after pci_dev_put: one lasting handle each.  */
struct pci_dev *nv_pci_handle(int, int, int);
void nv_pci_handles_free(void);
#endif

/* No IOMMU domain is made for the card.  Memory is one zone from page 0. */
#define	__IOMMU_DOMAIN_DMA_API	0
#define	zone_start_pfn		__z_unused

#endif	/* NVIDIA_RM_GLUE_H */
