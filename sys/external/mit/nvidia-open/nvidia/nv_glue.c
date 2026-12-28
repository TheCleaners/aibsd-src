/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * What NVIDIA's interface to the kernel (dist/kernel-open/nvidia) needs
 * beyond the drm2 Linux layer, and what stands in for its sources that
 * are not built (import.conf, [nvidia.modules.nvidia.skip]).
 */

#include "nv-linux.h"
#include "nv-caps.h"
#include "nv-procfs.h"
#include <linux/firmware.h>
#include <sys/filedesc.h>
#include <uvm/uvm_physseg.h>
#include <sys/mman.h>
#include <ddb/db_active.h>
#include <dev/pci/pcireg.h>
#include <dev/pci/pcivar.h>

const char *pNVRM_ID = "NVIDIA UNIX Open Kernel Module for x86_64  " NV_VERSION_STRING;

/* memory */
phys_addr_t
glue_virt_to_phys(const void *p)
{
	paddr_t pa = 0;

	if (!pmap_extract(pmap_kernel(), (vaddr_t)p, &pa))
		panic("nvidia: no physical address for %p", p);
	return pa;
}
struct page *glue_virt_to_page(const void *p) { return pfn_to_page(glue_virt_to_phys(p) >> PAGE_SHIFT); }
void *phys_to_virt(phys_addr_t pa) { vaddr_t va; return mm_md_direct_mapped_phys(pa & ~PAGE_MASK_GLUE, &va) ? (char *)va + (pa & PAGE_MASK_GLUE) : NULL; }
bool virt_addr_valid(const void *p) { return !is_vmalloc_addr(p); }
unsigned long node_start_pfn(int n) { return 0; }
unsigned long
node_end_pfn(int n)
{
	uvm_physseg_t s; paddr_t e = 0;

	for (s = uvm_physseg_get_first(); uvm_physseg_valid_p(s); s = uvm_physseg_get_next(s))
		e = MAX(e, uvm_physseg_get_end(s));
	return e;
}
void *__vmalloc(unsigned long n, gfp_t gfp, pgprot_t prot) { return vmalloc_gfp(n, gfp); }
/* Pages have one owner here.  Asked only for card memory added to system memory. */
int page_count(struct page *p) { return 1; }
static const struct dma_map_ops glue_dma_ops = { .map_resource = (void *)1, .map_phys = (void *)1 };
const void *get_dma_ops(struct device *dev) { return &glue_dma_ops; }

/* PCI */
int glue_pci_hdr_type(struct pci_dev *pdev) { u8 h = 0; pci_read_config_byte(pdev, 0x0e, &h); return h & 0x7f; }
void pci_stop_and_remove_bus_device(struct pci_dev *pdev) { printf("nvidia: device removal not supported\n"); }

/* threads, locks, tasks */
struct pid *glue_get_task_pid(struct task_struct *t) { return get_pid(task_tgid(t)); }
void dump_stack(void) { printf("nvidia: dump_stack\n"); }
unsigned char
glue_iterate_files(int (*fn)(const void *, struct file *, unsigned), void *cookie)
{
	int fd, hit = 0, last = curproc->p_fd->fd_lastfile;
	struct file *f;

	for (fd = 0; fd <= last && !hit; fd++) {
		if ((f = fget(fd)) == NULL)
			continue;
		hit = (*fn)(cookie, f, fd);
		fput(f);
	}
	return hit != 0;
}
unsigned long
simple_strtoul(const char *s, char **end, unsigned base)
{
	return strtoul(s, end, base);
}

/*
 * Capabilities: Linux programs get the right to manage multi-instance GPUs
 * and memory shared between machines by opening files of
 * /proc/driver/nvidia/capabilities.  There are none, so nobody has it.
 */
nv_cap_t *nv_cap_init(const char *path) { static int root; return (nv_cap_t *)&root; }
nv_cap_t *nv_cap_create_dir_entry(nv_cap_t *p, const char *n, int m) { static int dir; return (nv_cap_t *)&dir; }
nv_cap_t *nv_cap_create_file_entry(nv_cap_t *p, const char *n, int m) { static int file; return (nv_cap_t *)&file; }
void nv_cap_destroy_entry(nv_cap_t *c) { }
int nv_cap_validate_and_dup_fd(const nv_cap_t *c, int fd) { return -1; }
int nv_cap_validate_fd(const nv_cap_t *c, int fd) { return -1; }
void nv_cap_close_fd(int fd) { }
int nv_cap_drv_init(void) { return 0; }
void nv_cap_drv_exit(void) { }
int nv_caps_imex_channel_get(int fd) { return -1; }
int nv_caps_imex_channel_count(void) { return 0; }
int nv_caps_imex_init(void) { return 0; }
void nv_caps_imex_exit(void) { }

/* Tegra */
void nv_clk_clear_handles(nv_state_t *nv) { }
NV_STATUS nv_clk_get_handles(nv_state_t *nv) { return NV_ERR_NOT_SUPPORTED; }
NV_STATUS nv_enable_clk(nv_state_t *nv, TEGRASOC_WHICH_CLK w) { return NV_ERR_NOT_SUPPORTED; }
void nv_disable_clk(nv_state_t *nv, TEGRASOC_WHICH_CLK w) { }
NV_STATUS nv_get_max_freq(nv_state_t *nv, TEGRASOC_WHICH_CLK w, NvU32 *f) { return NV_ERR_NOT_SUPPORTED; }
NV_STATUS nv_set_freq(nv_state_t *nv, TEGRASOC_WHICH_CLK w, NvU32 f) { return NV_ERR_NOT_SUPPORTED; }
NV_STATUS nv_get_carveout_info(NvU64 *a, NvU64 *b) { return NV_ERR_NOT_SUPPORTED; }
NV_STATUS nv_get_current_irq_priv_data(nv_state_t *nv, NvU32 *d) { return NV_ERR_NOT_SUPPORTED; }
nv_soc_irq_type_t nv_get_current_irq_type(nv_state_t *nv) { return 0; }
int nv_soc_register_irqs(nv_state_t *nv) { return -ENXIO; }
void nv_soc_free_irqs(nv_state_t *nv) { }
int nv_platform_count_devices(void) { return 0; }

/* There are no control groups. */
void *os_cgroup_for_pid(int pid, void *info, int impl) { return NULL; }

/* NVLink's helpers; the library itself has no links to manage here */
void *nvlink_malloc(NvU64 n) { return kmalloc(n, GFP_KERNEL); }
void nvlink_free(void *p) { kfree(p); }
void *nvlink_memcpy(void *d, const void *s, NvU64 n) { return memcpy(d, s, n); }
void *nvlink_memset(void *d, int v, NvU64 n) { return memset(d, v, n); }
int nvlink_strcmp(const char *a, const char *b) { return strcmp(a, b); }
char *nvlink_strcpy(char *d, const char *s) { return strcpy(d, s); }
NvU64 nvlink_strlen(const char *s) { return strlen(s); }
void nvlink_sleep(unsigned ms) { nv_sleep_ms(ms); }
void nvlink_assert(int cond) { if (!cond) printf("NVLink: assertion failed\n"); }
void nvlink_print(const char *file, int line, const char *fn, int lvl, const char *fmt, ...) { }
int nvlink_is_admin(void) { return NV_IS_SUSER(); }
int nvlink_is_fabric_manager(void *p) { return 0; }
int nvlink_acquire_fabric_mgmt_cap(void *p, NvU64 d) { return -1; }
NvU64 nvlink_get_platform_time(void) { return nv_ktime_get_raw_ns(); }
int nvlink_core_init(void) { return 0; }
void nvlink_core_exit(void) { }
int nvswitch_init(void) { return 0; }
void nvswitch_exit(void) { }
#include "nv_switch_stubs.h"

int
pci_enable_msix_range(struct pci_dev *pdev, struct msix_entry *e, int min, int max)
{
	int i, n = pci_alloc_irq_vectors(pdev, min, max, PCI_IRQ_MSIX);

	for (i = 0; i < n; i++)
		e[i].vector = pci_irq_vector(pdev, e[i].entry);
	return n;
}
struct nv_pcih {
	struct nv_pcih *next;
	int dom, bus, devfn;
	struct pci_dev *pdev;
};
static struct nv_pcih *nv_pcihs;
static DEFINE_MUTEX(nv_pcih_lock);

struct pci_dev *
nv_pci_handle(int dom, int bus, int devfn)
{
	struct nv_pcih *h;
	struct pci_dev *pdev;

	mutex_lock(&nv_pcih_lock);
	for (h = nv_pcihs; h != NULL; h = h->next)
		if (h->dom == dom && h->bus == bus && h->devfn == devfn)
			break;
	if (h == NULL &&
	    (pdev = pci_get_domain_bus_and_slot(dom, bus, devfn)) != NULL) {
		h = kzalloc(sizeof(*h), GFP_KERNEL);
		h->dom = dom;
		h->bus = bus;
		h->devfn = devfn;
		h->pdev = pdev;
		h->next = nv_pcihs;
		nv_pcihs = h;
	}
	mutex_unlock(&nv_pcih_lock);
	return h != NULL ? h->pdev : NULL;
}

/*
 * Take the driver off a card that no program has open and none can open
 * any more, without waiting for ever: vendor is NVIDIA's shutdown method,
 * which does all that remove does, or gives up if the card is in use.
 */
void nv_sensors_detach(struct pci_dev *);

int
nv_glue_remove(struct pci_dev *pdev, void (*vendor)(struct pci_dev *))
{
	nv_linux_state_t *nvl = pci_get_drvdata(pdev);
	int ms;

	if (nvl == NULL)
		return 0;
	/* What nvidia_drm uses itself.  Asked again below, it has nothing. */
	nvidia_modeset_remove(nvl->nv_state.gpu_id);
	/* nvidia_modeset closes files that were closed for it later. */
	for (ms = 0; atomic64_read(&nvl->usage_count) != 0 && ms < 2000;
	    ms += 50)
		msleep(50);
	if (atomic64_read(&nvl->usage_count) != 0) {
		printf("nvidia: the driver itself still uses the card "
		    "(count %lld): not removed\n",
		    (long long)atomic64_read(&nvl->usage_count));
		return EBUSY;
	}
	nv_sensors_detach(pdev);
	(*vendor)(pdev);
	return pci_get_drvdata(pdev) != NULL ? EBUSY : 0;
}

/*
 * The machine goes down, and the card is in use: it shall not touch the
 * memory or interrupt any more.  is_shutdown tells the resource manager
 * not to expect answers of the card.
 */
void
nv_glue_quiesce(struct pci_dev *pdev)
{
	const pci_chipset_tag_t pc = pdev->pd_pa.pa_pc;
	const pcitag_t tag = pdev->pd_pa.pa_tag;
	nv_linux_state_t *nvl = pci_get_drvdata(pdev);
	pcireg_t reg;

	printf("nvidia: still in use: bus mastering and interrupts off\n");
	if (nvl != NULL)
		nvl->nv_state.is_shutdown = NV_TRUE;
	/* INTx first, or the card falls back to it without MSI. */
	reg = pci_conf_read(pc, tag, PCI_COMMAND_STATUS_REG) & 0xffff;
	reg |= PCI_COMMAND_INTERRUPT_DISABLE;
	pci_conf_write(pc, tag, PCI_COMMAND_STATUS_REG, reg);
	if (pdev->msi_cap != 0) {
		reg = pci_conf_read(pc, tag, pdev->msi_cap + PCI_MSI_CTL);
		pci_conf_write(pc, tag, pdev->msi_cap + PCI_MSI_CTL,
		    reg & ~PCI_MSI_CTL_MSI_ENABLE);
	}
	if (pdev->msix_cap != 0) {
		reg = pci_conf_read(pc, tag, pdev->msix_cap + PCI_MSIX_CTL);
		pci_conf_write(pc, tag, pdev->msix_cap + PCI_MSIX_CTL,
		    reg & ~PCI_MSIX_CTL_ENABLE);
	}
	reg = pci_conf_read(pc, tag, PCI_COMMAND_STATUS_REG) & 0xffff;
	pci_conf_write(pc, tag, PCI_COMMAND_STATUS_REG,
	    reg & ~PCI_COMMAND_MASTER_ENABLE);
	udelay(1);	/* as NVIDIA's shutdown: until it has taken effect */
}

void
nv_pci_handles_free(void)
{
	struct nv_pcih *h;

	while ((h = nv_pcihs) != NULL) {
		nv_pcihs = h->next;
		pci_dev_put(h->pdev);
		kfree(h);
	}
}
