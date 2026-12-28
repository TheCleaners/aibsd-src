/*
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * What nvidia-uvm needs beyond the drm2 Linux layer.
 */
#include "uvm_linux.h"
#include <sys/kmem.h>
#include <uvm/uvm_physseg.h>
#include "nvidia_uvm_glue.h"

/*
 * Memory.  All memory is one node, which has all CPUs; device addresses
 * are physical addresses (no translation is set up for the card).
 */

unsigned long
node_start_pfn(int n)
{
	return 0;
}

unsigned long
node_end_pfn(int n)
{
	uvm_physseg_t s;
	paddr_t e = 0;

	for (s = uvm_physseg_get_first(); uvm_physseg_valid_p(s);
	     s = uvm_physseg_get_next(s))
		e = MAX(e, uvm_physseg_get_end(s));
	return e;
}

phys_addr_t
dma_to_phys(struct device *dev, dma_addr_t a)
{
	return a;
}

bool
virt_addr_valid(const void *p)
{
	return !is_vmalloc_addr(p);
}

void *
phys_to_virt(phys_addr_t pa)
{
	vaddr_t va;

	if (!mm_md_direct_mapped_phys(trunc_page(pa), &va))
		panic("nvidia-uvm: %#lx is not in the direct map",
		    (unsigned long)pa);
	return (char *)va + (pa & (PAGE_SIZE - 1));
}

/*
 * Pages of card memory for other PCI devices (device_p2p): the driver
 * refuses to make them, as the kernel has no such pages.
 */
void
set_page_count(struct page *page, int n)
{
	panic("nvidia-uvm: page without a count");
}

/*
 * CPU sets
 */
static struct cpumask glue_all_cpus;

const struct cpumask *
cpumask_of_node(int n)
{
	return &glue_all_cpus;
}

bool
cpumask_empty(const struct cpumask *m)
{
	unsigned i;

	for (i = 0; i < __arraycount(m->bits); i++) {
		if (m->bits[i] != 0)
			return false;
	}
	return true;
}

bool
cpumask_subset(const struct cpumask *a, const struct cpumask *b)
{
	unsigned i;

	for (i = 0; i < __arraycount(a->bits); i++) {
		if (a->bits[i] & ~b->bits[i])
			return false;
	}
	return true;
}

void
cpumask_set_cpu(unsigned c, struct cpumask *m)
{
	KASSERT(c / 64 < __arraycount(m->bits));
	atomic_or_ulong(&m->bits[c / 64], 1UL << (c % 64));
}

/* Only ever called with a node's CPUs, which are all of them. */
int
set_cpus_allowed_ptr(struct task_struct *t, const struct cpumask *m)
{
	return m == &glue_all_cpus ? 0 : -EINVAL;
}

/*
 * Processes
 */
pid_t
task_tgid_vnr(struct task_struct *t)
{
	return task_tgid_nr(t);
}

/* For assertions: the layer calls the driver's handlers as Linux would. */
int
glue_mm_is_locked(struct mm_struct *mm)
{
	return 1;
}

/* The address names the lock in the driver's lock order records. */
struct rw_semaphore *
glue_mm_lock(struct mm_struct *mm)
{
	return (struct rw_semaphore *)mm;
}

/* As mmget_not_zero in nvidia_glue.h: not supported. */
long
get_user_pages_remote(struct mm_struct *mm, unsigned long start,
    unsigned long n, unsigned flags, struct page **pages, int *locked)
{
	return -EOPNOTSUPP;
}

vm_fault_t
handle_mm_fault(struct vm_area_struct *vma, unsigned long addr,
    unsigned flags, void *regs)
{
	return VM_FAULT_SIGBUS;
}

int
vm_fault_to_errno(vm_fault_t f, int flags)
{
	if (f & VM_FAULT_OOM)
		return -ENOMEM;
	if (f & (VM_FAULT_SIGBUS | VM_FAULT_SIGSEGV))
		return -EFAULT;
	return 0;
}

void
dump_stack(void)
{
	printf("nvidia-uvm: called from %p\n", __builtin_return_address(0));
}

/* Spreads thread pointers over a table. */
u32
jhash_2words(u32 a, u32 b, u32 seed)
{
	uint64_t h = (((uint64_t)a << 32) | b) ^ seed;

	h *= 0x9e3779b97f4a7c15ULL;
	return (h ^ (h >> 32)) & 0xffffffff;
}

/* Tests of the driver's own (uvm_enable_builtin_tests): not built. */
int
nv_kthread_q_run_self_test(void)
{
	return -EOPNOTSUPP;
}

/*
 * The driver asks for any free major; the module's open needs to know it.
 */
static dev_t glue_dev;

#undef alloc_chrdev_region
int
glue_alloc_chrdev_region(dev_t *d, unsigned first, unsigned n,
    const char *name)
{
	int ret = linux_alloc_chrdev_region(d, first, n, name);

	if (ret == 0)
		glue_dev = *d;
	return ret;
}

int
nvidia_uvm_open_minor(unsigned m, int flags)
{
	return linux_chrdev_open(MAJOR(glue_dev), MKDEV(MAJOR(glue_dev), m),
	    flags);
}

/*
 * /proc/driver/nvidia-uvm: statistics for people, not there.  The driver
 * asks for something other than NULL.
 */
static int glue_no_proc;
#define	NO_PROC	((struct proc_dir_entry *)&glue_no_proc)

struct proc_dir_entry *
proc_create_data(const char *name, umode_t mode, struct proc_dir_entry *dir,
    const void *ops, void *data)
{
	return NO_PROC;
}

struct proc_dir_entry *
proc_mkdir_mode(const char *name, umode_t mode, struct proc_dir_entry *dir)
{
	return NO_PROC;
}

struct proc_dir_entry *
proc_symlink(const char *name, struct proc_dir_entry *dir, const char *to)
{
	return NO_PROC;
}

void
proc_remove(struct proc_dir_entry *e)
{
}

void *
PDE_DATA(const struct inode *ip)
{
	panic("nvidia-uvm: no file of /proc can be open");
}

void
nvidia_uvm_glue_init(void)
{
	unsigned c;

	for (c = 0; c < ncpu; c++)
		cpumask_set_cpu(c, &glue_all_cpus);
}
