/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * What NVIDIA's sources under kernel-open/ use of Linux and the drm2
 * Linux layer does not have.  Included before anything else in each of
 * them.
 */
#ifndef NVIDIA_GLUE_H
#define	NVIDIA_GLUE_H
#include <linux/version.h>
#ifndef KERNEL_VERSION
#define KERNEL_VERSION(a,b,c) (((a) << 16) + ((b) << 8) + (c))
#endif
#ifndef LINUX_VERSION_CODE
#define LINUX_VERSION_CODE KERNEL_VERSION(7,3,0)
#endif
#include <linux/types.h>
#include <linux/kernel.h>
#include <linux/ktime.h>
#include <linux/smp.h>
#include <linux/time.h>
#include <linux/mm.h>
#include <linux/slab.h>
#include <linux/bitmap.h>
#include <linux/bitops.h>
#include <linux/atomic.h>
#include <linux/completion.h>
#include <linux/wait.h>
#include <linux/sched.h>
#include <linux/rwsem.h>
#include <linux/percpu.h>
#include <linux/proc_fs.h>
#include <linux/cdev.h>
#include <linux/kthread.h>
#include <linux/wait_bit.h>
#include <linux/seq_file.h>
#include <linux/fs.h>
#include <linux/pci.h>
#include <linux/dma-mapping.h>
#include <linux/vmalloc.h>
#include <linux/clk.h>
#include <uvm/uvm_extern.h>
#undef UVM_PROT_NONE		/* NVIDIA's enum of the same name */

#ifndef MSEC_PER_SEC
#define MSEC_PER_SEC 1000L
#endif
#ifndef EBADFD
#define EBADFD 77
#endif
#ifndef ____cacheline_aligned_in_smp
#define ____cacheline_aligned_in_smp __aligned(64)
#endif
#ifndef PCI_BASE_ADDRESS_MEM_TYPE_64
#define PCI_BASE_ADDRESS_MEM_TYPE_64 0x04
#endif
#ifndef GFP_HIGHUSER_MOVABLE
#define GFP_HIGHUSER_MOVABLE GFP_HIGHUSER
#endif
#ifndef no_printk
#define no_printk(...) ({ if (0) printk(__VA_ARGS__); 0; })
#endif
static inline const char *kbasename(const char *p) { const char *s = strrchr(p, '/'); return s ? s + 1 : p; }

/* atomics */
#define atomic64_dec_and_test(v) (atomic64_dec_return(v) == 0)
#define atomic_long_inc(v) atomic64_inc((atomic64_t *)(v))
#define atomic_long_dec(v) atomic64_dec((atomic64_t *)(v))
#define atomic_long_read_acquire(v) ({ long _r = atomic64_read((atomic64_t *)(v)); smp_rmb(); _r; })
#define atomic_long_set_release(v, x) do { smp_mb(); atomic64_set((atomic64_t *)(v), (x)); } while (0)

/* one memory node: the layer has the sets */
#include <linux/nodemask.h>
unsigned long node_start_pfn(int), node_end_pfn(int);

/* CPU sets: real ones, the layer has only all CPUs and none */
#include <linux/cpumask.h>
#undef cpumask_of_node
#define cpumask glue_cpumask
struct cpumask { unsigned long bits[256 / 64]; };
typedef struct cpumask cpumask_t;
bool cpumask_empty(const struct cpumask *), cpumask_subset(const struct cpumask *, const struct cpumask *);
const struct cpumask *cpumask_of_node(int);
void cpumask_set_cpu(unsigned, struct cpumask *);
unsigned glue_next_cpu(int, const struct cpumask *);
#define for_each_cpu(c, m) for ((c) = glue_next_cpu(-1, (m)); (c) < 256; (c) = glue_next_cpu((c), (m)))
#define num_possible_cpus() ((unsigned)ncpu)
int set_cpus_allowed_ptr(struct task_struct *, const struct cpumask *);
#define get_cpu() ({ kpreempt_disable(); (int)cpu_number(); })
#define put_cpu() kpreempt_enable()


/* pages and address spaces */
struct dev_pagemap;
struct dev_pagemap *page_pgmap(const struct page *);
bool is_device_private_page(const struct page *);
int page_count(struct page *);
void set_page_count(struct page *, int);
bool virt_addr_valid(const void *);
void *phys_to_virt(phys_addr_t);
phys_addr_t dma_to_phys(struct device *, dma_addr_t);
const void *get_dma_ops(struct device *);
void *__vmalloc(unsigned long, gfp_t, pgprot_t);
int glue_mm_is_locked(struct mm_struct *);
struct rw_semaphore *glue_mm_lock(struct mm_struct *);
/*
 * Memory of the process that the driver did not map itself: needs pages
 * that stay while the card uses them.  Reached by UVM_POPULATE_PAGEABLE and
 * the profiling interface only; they fail cleanly.
 */
#include <linux/sched/mm.h>
#define	mmget_not_zero(mm)	((void)(mm), false)
long get_user_pages_remote(struct mm_struct *, unsigned long, unsigned long, unsigned, struct page **, int *);
vm_fault_t handle_mm_fault(struct vm_area_struct *, unsigned long, unsigned, void *);
int vm_fault_to_errno(vm_fault_t, int);
pid_t task_tgid_vnr(struct task_struct *);
void dump_stack(void);
u32 jhash_2words(u32, u32, u32);
#define KSTK_EIP(t) 0UL
/* The cache mode in a pgprot_t: pmap_enter's flags */
#undef _PAGE_CACHE_MASK
#define _PAGE_CACHE_MASK PMAP_CACHE_MASK
#define _PAGE_CACHE_MODE_WC PMAP_WRITE_COMBINE
#define cachemode2protval(m) (m)

struct clk { const char *name; };
#undef order_base_2
#define order_base_2(n) (__builtin_constant_p(n) ? ((n) <= 1 ? 0 : 64 - __builtin_clzl((unsigned long)(n) - 1)) : ((n) <= 1 ? 0 : 64 - __builtin_clzl((unsigned long)(n) - 1)))
#ifndef atomic64_dec_return
#define atomic64_dec_return(v) atomic64_add_return(-1, (v))
#endif
#ifndef atomic64_dec
#define atomic64_dec(v) atomic64_sub(1, (v))
#endif
#undef alloc_chrdev_region
#define alloc_chrdev_region glue_alloc_chrdev_region
int glue_alloc_chrdev_region(dev_t *, unsigned, unsigned, const char *);
#define uvm_init nvidia_uvm_init	/* the kernel has its own uvm_init() */
/* per-CPU data */
#undef DEFINE_PER_CPU
#undef per_cpu_ptr
#undef per_cpu
#undef this_cpu_ptr
#define DEFINE_PER_CPU(t, n) __typeof__(t) n[MAXCPUS]
#define per_cpu(n, c) ((n)[c])
#define per_cpu_ptr(p, c) (&(*(p))[c])
#define get_cpu_var(n) (*({ kpreempt_disable(); &(n)[cpu_number()]; }))
#define put_cpu_var(n) kpreempt_enable()
/* /proc */
struct proc_dir_entry; struct inode; struct file;
struct proc_dir_entry *proc_create_data(const char *, umode_t, struct proc_dir_entry *, const void *, void *);
struct proc_dir_entry *proc_mkdir_mode(const char *, umode_t, struct proc_dir_entry *);
struct proc_dir_entry *proc_symlink(const char *, struct proc_dir_entry *, const char *);
void proc_remove(struct proc_dir_entry *);
void *PDE_DATA(const struct inode *);
int single_open(struct file *, int (*)(struct seq_file *, void *), void *);
int single_release(struct inode *, struct file *);
ssize_t seq_read(struct file *, char __user *, size_t, loff_t *);
loff_t seq_lseek(struct file *, loff_t, int);

/*
 * dma_addr_t is unsigned long, and NVIDIA's 64-bit number unsigned long
 * long.
 */
static inline void *
nv_glue_dma_alloc_coherent(struct device *dev, size_t size, void *addrp,
    gfp_t gfp)
{
	return dma_alloc_coherent(dev, size, (dma_addr_t *)addrp, gfp);
}
#undef	dma_alloc_coherent
#define	dma_alloc_coherent(dev, size, addrp, gfp)			      \
({									      \
	CTASSERT(sizeof(*(addrp)) == sizeof(dma_addr_t));		      \
	nv_glue_dma_alloc_coherent((dev), (size), (addrp), (gfp));	      \
})

#include "../replaced/kernel-open/common/inc/nv-mm.h"

#endif	/* NVIDIA_GLUE_H */
