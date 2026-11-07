/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (c) 2019 MediaTek Inc.
*/

#include "mtk_legacy_drm_compat.h"
#include <drm/drm_gem.h>
#include <linux/dma-buf.h>
#include <linux/dma-mapping.h>
#include <linux/of.h>
#include <drm/mediatek_drm.h>
#include <linux/iommu.h>
#include <linux/kmemleak.h>

#include "mtk_drm_drv.h"
#include "mtk_drm_gem.h"
#include "mtk_fence.h"
#include "mtk_drm_session.h"
#include "mtk_drm_mmp.h"
#include "ion_drv.h"
#include "ion_priv.h"
#include "ion_sec_heap.h"
#include <soc/mediatek/smi.h>
#if defined(CONFIG_MTK_IOMMU_V2)
#include "mt_iommu.h"
#include "mtk_iommu_ext.h"
#include "mtk/mtk_ion.h"
#endif

/*
 * ares: 6.x DRM core calls into obj->funcs unconditionally:
 *   drm_gem_handle_create_tail(): if (obj->funcs->open)   -> NULL deref
 *   drm_gem_object_free():        obj->funcs->free(obj)
 *   drm_gem_mmap_obj():           obj->funcs->vm_ops / obj->funcs->mmap
 * The 4.19-era port never set it, so the first dumb-buffer handle_create
 * oopsed with a NULL deref at NULL+8 (seen from TWRP, pid 124).
 */
static int mtk_drm_gem_object_mmap(struct drm_gem_object *obj,
				   struct vm_area_struct *vma);

static const struct vm_operations_struct mtk_drm_gem_vm_ops = {
	.open = drm_gem_vm_open,
	.close = drm_gem_vm_close,
};

static const struct drm_gem_object_funcs mtk_drm_gem_funcs = {
	.free = mtk_drm_gem_free_object,
	.mmap = mtk_drm_gem_object_mmap,
	.vm_ops = &mtk_drm_gem_vm_ops,
};

static struct mtk_drm_gem_obj *mtk_drm_gem_init(struct drm_device *dev,
						unsigned long size)
{
	struct mtk_drm_gem_obj *mtk_gem_obj;
	int ret;

	size = round_up(size, PAGE_SIZE);

	if (size == 0)
		return ERR_PTR(-EINVAL);

	mtk_gem_obj = kzalloc(sizeof(*mtk_gem_obj), GFP_KERNEL);
	if (!mtk_gem_obj)
		return ERR_PTR(-ENOMEM);

	ret = drm_gem_object_init(dev, &mtk_gem_obj->base, size);
	if (ret != 0) {
		DDPPR_ERR("failed to initialize gem object\n");
		kfree(mtk_gem_obj);
		return ERR_PTR(ret);
	}

	mtk_gem_obj->base.funcs = &mtk_drm_gem_funcs;

	return mtk_gem_obj;
}

/* Following function is not used in mtk_drm_fb_gem_insert() so far,*/
/* Need verify before use it. */
static struct sg_table *mtk_gem_vmap_pa(struct mtk_drm_gem_obj *mtk_gem,
					phys_addr_t pa, int cached,
					struct device *dev,
					unsigned long *fb_pa)
{
	phys_addr_t pa_align;
	//phys_addr_t addr;
	uint size, sz_align, npages, i;
	struct page **pages;
	pgprot_t pgprot;
	void *va_align;
	struct sg_table *sgt;
	unsigned long attrs;

	size = mtk_gem->size;
	pa_align = round_down(pa, PAGE_SIZE);
	sz_align = ALIGN(pa + size - pa_align, PAGE_SIZE);
	npages = sz_align / PAGE_SIZE;

	pages = kmalloc_array(npages, sizeof(struct page *), GFP_KERNEL);
	if (!pages)
		return NULL;

	pgprot = cached ? PAGE_KERNEL : pgprot_writecombine(PAGE_KERNEL);
	for (i = 0; i < npages; i++)
		pages[i] = phys_to_page(pa_align + i * PAGE_SIZE);

	va_align = vmap(pages, npages, VM_MAP, pgprot);

	sgt = kzalloc(sizeof(*sgt), GFP_KERNEL);
	if (!sgt) {
		DDPPR_ERR("sgt creation failed\n");
		kfree(pages);
		return NULL;
	}

	sg_alloc_table_from_pages(sgt, pages, npages, 0, size, GFP_KERNEL);
	attrs = DMA_ATTR_SKIP_CPU_SYNC;
	dma_map_sg_attrs(dev, sgt->sgl, sgt->nents, 0, attrs);
	*fb_pa = sg_dma_address(sgt->sgl);

	mtk_gem->cookie = va_align;

	kfree(pages);

	return sgt;
}
#if 0
static void mtk_gem_vmap_pa_legacy(phys_addr_t pa, uint size,
				   struct mtk_drm_gem_obj *mtk_gem)
{
#if defined(CONFIG_MTK_IOMMU_V2)
	struct ion_client *client;
	struct ion_handle *handle;
	struct ion_mm_data mm_data;

	mtk_gem->cookie = (void *)ioremap(pa, size);
	mtk_gem->kvaddr = mtk_gem->cookie;

	client = mtk_drm_gem_ion_create_client("disp_fb0");
	handle =
		ion_alloc(client, size, (size_t)mtk_gem->kvaddr,
			  ION_HEAP_MULTIMEDIA_MAP_MVA_MASK, 0);
	if (IS_ERR(handle)) {
		DDPPR_ERR("ion alloc failed, handle:0x%p\n", handle);
		return;
	}

	/* use get_iova replace config_buffer & get_phys*/
	memset((void *)&mm_data, 0, sizeof(struct ion_mm_data));
	/* should use Your HW port id, please don't use other's port id */
	mm_data.get_phys_param.module_id = 0;
	mm_data.get_phys_param.kernel_handle = handle;
	mm_data.mm_cmd = ION_MM_GET_IOVA;

	if (ion_kernel_ioctl(client, ION_CMD_MULTIMEDIA,
				 (unsigned long)&mm_data) < 0) {
		DDPPR_ERR("ion config failed, handle:0x%p\n", handle);
		mtk_drm_gem_ion_free_handle(client, handle,
				__func__, __LINE__);
		return;
	}
	mtk_gem->sec = false;
	mtk_gem->dma_addr = (unsigned int)mm_data.get_phys_param.phy_addr;
	mtk_gem->size = mm_data.get_phys_param.len;
#endif
}
#endif
static inline void *mtk_gem_dma_alloc(struct device *dev, size_t size,
				       dma_addr_t *dma_handle, gfp_t flag,
				       unsigned long attrs, const char *name,
				       int line)
{
	void *va;

	DDPINFO("D_ALLOC:%s[%d], dma:0x%p, size:%ld\n", name, line,
			dma_handle, size);
	DRM_MMP_EVENT_START(dma_alloc, line, 0);
	va = dma_alloc_attrs(dev, size, dma_handle,
					flag, attrs);

	DRM_MMP_EVENT_END(dma_alloc, (unsigned long)dma_handle,
			(unsigned long)size);
	return va;
}

static inline void mtk_gem_dma_free(struct device *dev, size_t size,
				     void *cpu_addr, dma_addr_t dma_handle,
				     unsigned long attrs, const char *name,
				     int line)
{
	DDPINFO("D_FREE:%s[%d], dma:0x%llx, size:%ld\n", name, line,
			dma_handle, size);
	DRM_MMP_EVENT_START(dma_free, (unsigned long)dma_handle,
			(unsigned long)size);
	dma_free_attrs(dev, size, cpu_addr, dma_handle,
					attrs);

	DRM_MMP_EVENT_END(dma_free, line, 0);
}

struct mtk_drm_gem_obj *mtk_drm_fb_gem_insert(struct drm_device *dev,
					      size_t size, phys_addr_t fb_base,
					      unsigned int vramsize)
{
	struct mtk_drm_gem_obj *mtk_gem;
	struct drm_gem_object *obj;
	struct sg_table *sgt;
	unsigned long fb_pa = 0;

	DDPINFO("%s+\n", __func__);
	mtk_gem = mtk_drm_gem_init(dev, vramsize);
	if (IS_ERR(mtk_gem))
		return ERR_CAST(mtk_gem);

	obj = &mtk_gem->base;

	mtk_gem->size = size;
	mtk_gem->dma_attrs = DMA_ATTR_WRITE_COMBINE;

	sgt = mtk_gem_vmap_pa(mtk_gem, fb_base, 0, dev->dev, &fb_pa);

	mtk_gem->sec = false;
#ifndef CONFIG_MTK_DISPLAY_M4U
	mtk_gem->dma_addr = fb_base;
#else
	mtk_gem->dma_addr = (dma_addr_t)fb_pa;
#endif
	mtk_gem->kvaddr = mtk_gem->cookie;
	mtk_gem->sg = sgt;

	DDPINFO("%s cookie = %p dma_addr = %pad pa = 0x%lx size = %zu\n", __func__,
		mtk_gem->cookie, &mtk_gem->dma_addr, (unsigned long)fb_base, size);

	return mtk_gem;
}

void mtk_drm_fb_gem_release(struct drm_device *dev)
{
	struct mtk_drm_private *priv = dev->dev_private;
	struct mtk_drm_gem_obj *mtk_gem = to_mtk_gem_obj(priv->fbdev_bo);

	sg_free_table(mtk_gem->sg);
	drm_gem_object_release(&mtk_gem->base);

	kfree(mtk_gem->sg);
	kfree(mtk_gem);
}

/*
 * ares: low-memory (below 4 GiB) backing store for the dumb buffers.
 * The display masters address physical memory and the OVL layer address
 * register is 32 bits wide, so a CMA page above 4 GiB can never be displayed.
 * alloc_pages_exact(GFP_DMA32) gives us contiguous low physical memory.
 */
#define ARES_LOW_SLOTS 32
struct ares_low_alloc {
	void *va;
	size_t size;
	dma_addr_t pa;
	bool used;
	/* true for slices carved out of the bootstrap framebuffer: they must
	 * not be handed back with free_pages_exact() */
	bool fixed;
};
static struct ares_low_alloc ares_low_allocs[ARES_LOW_SLOTS];

/* ares: the allocator that produced mtk_gem->cookie; decides how it is freed */
enum ares_gem_kind {
	ARES_GEM_DMA = 0,	/* dma_alloc_attrs() on the display master */
	ARES_GEM_POOL,		/* slice of the scanout reservation (memremap) */
	ARES_GEM_FB,		/* carve-out of the bootloader framebuffer */
	ARES_GEM_LOW,		/* alloc_pages_exact(GFP_DMA32) */
};

/* ares: track a slice that must not be handed back with free_pages_exact() */
static void ares_low_register_fixed(void *va, dma_addr_t pa, size_t size)
{
	int i;

	for (i = 0; i < ARES_LOW_SLOTS; i++) {
		if (!ares_low_allocs[i].used) {
			ares_low_allocs[i].va = va;
			ares_low_allocs[i].size = size;
			ares_low_allocs[i].pa = pa;
			ares_low_allocs[i].used = true;
			ares_low_allocs[i].fixed = true;
			return;
		}
	}
	DDPPR_ERR("ares: no free low-alloc slot for %zu bytes\n", size);
}

/*
 * ares: the low-memory model (GFP_DMA32 / 15 MiB pool / bootloader framebuffer
 * carve / shadow scanout / identity map) is a workaround for the assumption that
 * the display cannot reach buffers above 4 GiB.  4.19 needs none of it: it hands
 * every buffer to dma_alloc_attrs() on the display master, which owns the IOMMU
 * mapping.  Default to that model; set ares_legacy_gem=1 (needs a reboot, the
 * buffers are created when the client starts) to fall back.
 */
/*
 * ares: the display path on this port does not translate layer addresses
 * through the display IOMMU (a DMA-API-mapped MVA renders white, and no
 * translation fault is reported), so the buffers have to be reachable as
 * physical addresses below 4 GiB.  Keep the low-memory model enabled until the
 * DMA budget below 4 GiB is fixed at the DT level; ares_legacy_gem=0 switches
 * back to the pure 4.19 dma_alloc_attrs() path for experiments.
 */
static bool ares_legacy_gem = true;
module_param(ares_legacy_gem, bool, 0644);
MODULE_PARM_DESC(ares_legacy_gem, "Use the low-memory workaround instead of the 4.19 dma_alloc path");

bool mtk_drm_gem_legacy(void)
{
	return ares_legacy_gem;
}

/*
 * ares: 15 MiB shared DMA pool reserved by the bootloader at 0xbe000000 - the
 * only contiguous region below 4 GiB we can use for scanout.
 */
#define ARES_POOL_PA   0xbe000000
#define ARES_POOL_SIZE (15 * 1024 * 1024)

static phys_addr_t ares_pool_pa = ARES_POOL_PA;
static size_t ares_pool_size = ARES_POOL_SIZE;
static void *ares_pool_va;
static size_t ares_pool_used;
static bool ares_pool_parsed;

/* ares: pool slices, so a released scanout buffer can be handed out again */
struct ares_pool_slice {
	void *va;
	dma_addr_t pa;
	size_t size;
	bool used;
};
#define ARES_POOL_SLICES 16
static struct ares_pool_slice ares_pool_slices[ARES_POOL_SLICES];

/*
 * ares: the scanout budget is declared in the base DTB, not in the driver:
 * /reserved-memory/disp_scanout@c0000000 (compatible "mediatek,display-scanout")
 * reserves 128 MiB below 4 GiB for client buffers.  The hard-coded 15 MiB pool
 * stays as the fallback so an image with an older DTB still comes up.
 */
static void ares_pool_parse_dt(void)
{
	struct device_node *np;
	const __be32 *reg;
	int len = 0;

	if (ares_pool_parsed)
		return;
	ares_pool_parsed = true;

	np = of_find_compatible_node(NULL, NULL, "mediatek,display-scanout");
	if (!np)
		return;

	/* #address-cells = #size-cells = 2 in /reserved-memory */
	reg = of_get_property(np, "reg", &len);
	if (!reg || len < 16) {
		of_node_put(np);
		return;
	}
	ares_pool_pa = of_read_number(reg, 2);
	ares_pool_size = of_read_number(reg + 2, 2);
	of_node_put(np);

	if (!ares_pool_pa || !ares_pool_size) {
		ares_pool_pa = ARES_POOL_PA;
		ares_pool_size = ARES_POOL_SIZE;
		return;
	}
	pr_info("[ares] scanout reservation %pa (%zu MiB)\n",
		&ares_pool_pa, ares_pool_size >> 20);
}

/* ares: dma_addr -> kernel mapping of every client buffer (for shadow scanout) */
struct ares_buf_reg {
	dma_addr_t addr;
	void *va;
	size_t size;
	bool used;
};
static struct ares_buf_reg ares_bufs[24];

static void ares_buf_register(dma_addr_t addr, void *va, size_t size)
{
	int i;

	for (i = 0; i < 24; i++) {
		if (!ares_bufs[i].used) {
			ares_bufs[i].used = true;
			ares_bufs[i].addr = addr;
			ares_bufs[i].va = va;
			ares_bufs[i].size = size;
			return;
		}
	}
}

static void ares_buf_unregister(dma_addr_t addr)
{
	int i;

	for (i = 0; i < 24; i++) {
		if (ares_bufs[i].used && ares_bufs[i].addr == addr) {
			ares_bufs[i].used = false;
			ares_bufs[i].va = NULL;
			ares_bufs[i].size = 0;
			break;
		}
	}
}

void *mtk_drm_gem_lookup_kv(dma_addr_t addr, size_t *size)
{
	int i;

	for (i = 0; i < 24; i++) {
		if (ares_bufs[i].used && ares_bufs[i].addr == addr) {
			if (size)
				*size = ares_bufs[i].size;
			return ares_bufs[i].va;
		}
	}
	return NULL;
}

static struct mtk_drm_gem_obj *ares_fb_gem;
static size_t ares_fb_used;

dma_addr_t mtk_drm_gem_fb_pa(void)
{
	if (!ares_fb_gem)
		return 0;
	return ares_fb_gem->dma_addr;
}

void *mtk_drm_gem_fb_va(void)
{
	if (!ares_fb_gem || !ares_fb_gem->kvaddr)
		return NULL;
	return ares_fb_gem->kvaddr;
}

size_t mtk_drm_gem_fb_size(void)
{
	if (!ares_fb_gem || !ares_fb_gem->size)
		return 0;
	return ares_fb_gem->size;
}

dma_addr_t mtk_drm_gem_pool_pa(void)
{
	ares_pool_parse_dt();
	return ares_pool_pa;
}

void *mtk_drm_gem_pool_va(void)
{
	return ares_pool_va;
}

size_t mtk_drm_gem_pool_size(void)
{
	ares_pool_parse_dt();
	return ares_pool_size;
}

/*
 * ares: second low buffer from the bootloader frame buffer (0x77620000, below
 * 4 GiB).  It is idle while a DRM client owns the display, so it can back the
 * second dumb buffer.  Both TWRP buffers then live in low memory and the OVL can
 * scan either of them directly - no per-flip copy, no tearing.
 */
static void *ares_fb_alloc(struct drm_device *dev, size_t size, dma_addr_t *pa)
{
	struct mtk_drm_private *priv = dev->dev_private;
	struct mtk_drm_gem_obj *gem;
	size_t off;

	if (!priv || !priv->fbdev_bo)
		return NULL;

	if (!ares_fb_gem)
		ares_fb_gem = to_mtk_gem_obj(priv->fbdev_bo);

	gem = ares_fb_gem;
	if (!gem || !gem->kvaddr || !gem->size)
		return NULL;

	size = PAGE_ALIGN(size);
	if (ares_fb_used + size > gem->size)
		return NULL;

	off = ares_fb_used;
	*pa = gem->dma_addr + off;
	ares_fb_used += size;
	ARES_MARK("ARESDBG gem: fb-region alloc %zu -> pa=%pad\n", size, pa);

	{
		int i;

		for (i = 0; i < ARES_LOW_SLOTS; i++) {
			if (!ares_low_allocs[i].used) {
				ares_low_allocs[i].va = (char *)gem->kvaddr + off;
				ares_low_allocs[i].size = size;
				ares_low_allocs[i].pa = *pa;
				ares_low_allocs[i].used = true;
				ares_low_allocs[i].fixed = true;
				break;
			}
		}
	}

	return (char *)gem->kvaddr + off;
}

static void *ares_pool_alloc(size_t size, dma_addr_t *pa)
{
	int i;
	void *va;

	ares_pool_parse_dt();

	if (!ares_pool_va) {
		ares_pool_va = memremap(ares_pool_pa, ares_pool_size,
					MEMREMAP_WC);
		if (!ares_pool_va) {
			DDPPR_ERR("ares: cannot map the scanout pool\n");
			return NULL;
		}
		ARES_MARK("ARESDBG gem: pool mapped at %pa\n", &ares_pool_pa);
	}

	size = PAGE_ALIGN(size);
	if (size > ares_pool_size) {
		DDPPR_ERR("ares: %zu bytes does not fit the scanout pool\n",
			  size);
		return NULL;
	}

	/* hand out a released slice of the same size first (ping-pong clients) */
	for (i = 0; i < ARES_POOL_SLICES; i++) {
		if (!ares_pool_slices[i].used && ares_pool_slices[i].va &&
		    ares_pool_slices[i].size == size) {
			ares_pool_slices[i].used = true;
			*pa = ares_pool_slices[i].pa;
			va = ares_pool_slices[i].va;
			ares_low_register_fixed(va, *pa, size);
			ares_buf_register(*pa, va, size);
			memset(va, 0, size);
			ARES_MARK("ARESDBG gem: pool reuse %zu -> pa=%#llx\n",
				  size, (unsigned long long)*pa);
			return va;
		}
	}

	if (ares_pool_used + size > ares_pool_size)
		return NULL;   /* full: fall through to the other allocators */

	*pa = ares_pool_pa + ares_pool_used;
	va = (char *)ares_pool_va + (*pa - ares_pool_pa);

	for (i = 0; i < ARES_POOL_SLICES; i++) {
		if (!ares_pool_slices[i].va) {
			ares_pool_slices[i].va = va;
			ares_pool_slices[i].pa = *pa;
			ares_pool_slices[i].size = size;
			ares_pool_slices[i].used = true;
			break;
		}
	}
	/* pool memory is physical: ares_is_low_mem()/mmap need to see the slice */
	ares_low_register_fixed(va, *pa, size);

	ares_buf_register(*pa, va, size);
	ARES_MARK("ARESDBG gem: pool alloc %zu -> pa=%#llx\n", size,
		  (unsigned long long)*pa);
	ares_pool_used += size;
	memset(va, 0, size);
	return va;
}

static void *ares_low_alloc(size_t size, dma_addr_t *pa)
{
	int i;

	size = PAGE_ALIGN(size);
	for (i = 0; i < ARES_LOW_SLOTS; i++) {
		void *va;

		if (ares_low_allocs[i].used)
			continue;
		va = alloc_pages_exact(size, GFP_KERNEL | GFP_DMA32);
		if (!va) {
			DDPPR_ERR("ares_low_alloc: %zu bytes failed\n", size);
			return NULL;
		}
		ares_low_allocs[i].va = va;
		ares_low_allocs[i].size = size;
		ares_low_allocs[i].pa = page_to_phys(virt_to_page(va));
		ares_low_allocs[i].used = true;
		*pa = ares_low_allocs[i].pa;
		ARES_MARK("ARESDBG gem: low alloc %zu -> pa=%pad\n", size, pa);
		return va;
	}
	return NULL;
}

static bool ares_is_low_mem(void *va)
{
	int i;

	for (i = 0; i < ARES_LOW_SLOTS; i++) {
		if (ares_low_allocs[i].used && ares_low_allocs[i].va == va)
			return true;
	}
	return false;
}

static bool ares_low_free(void *va)
{
	int i;

	for (i = 0; i < ARES_LOW_SLOTS; i++) {
		if (ares_low_allocs[i].used && ares_low_allocs[i].va == va) {
			if (!ares_low_allocs[i].fixed)
				free_pages_exact(ares_low_allocs[i].va,
						 ares_low_allocs[i].size);
			ares_low_allocs[i].used = false;
			ares_low_allocs[i].va = NULL;
			return true;
		}
	}
	return false;
}

/* ares: give a scanout-pool slice back (and roll the bump pointer back) */
static bool ares_pool_free(void *va)
{
	int i;
	int again;

	for (i = 0; i < ARES_POOL_SLICES; i++) {
		if (ares_pool_slices[i].used && ares_pool_slices[i].va == va)
			break;
	}
	if (i == ARES_POOL_SLICES)
		return false;

	ares_pool_slices[i].used = false;
	ares_buf_unregister(ares_pool_slices[i].pa);

	do {
		again = 0;
		for (i = 0; i < ARES_POOL_SLICES; i++) {
			if (ares_pool_slices[i].va &&
			    !ares_pool_slices[i].used &&
			    ares_pool_slices[i].pa + ares_pool_slices[i].size ==
				    ares_pool_pa + ares_pool_used) {
				ares_pool_used -= ares_pool_slices[i].size;
				ares_pool_slices[i].va = NULL;
				ares_pool_slices[i].pa = 0;
				ares_pool_slices[i].size = 0;
				again = 1;
				break;
			}
		}
	} while (again);

	return true;
}


struct mtk_drm_gem_obj *mtk_drm_gem_create(struct drm_device *dev, size_t size,
					   bool alloc_kmap)
{
	struct mtk_drm_private *priv = dev->dev_private;
	struct mtk_drm_gem_obj *mtk_gem;
	struct drm_gem_object *obj;
	int ret;

	mtk_gem = mtk_drm_gem_init(dev, size);
	if (IS_ERR(mtk_gem))
		return ERR_CAST(mtk_gem);

	obj = &mtk_gem->base;

	mtk_gem->dma_attrs = DMA_ATTR_WRITE_COMBINE;

	if (!alloc_kmap)
		mtk_gem->dma_attrs |= DMA_ATTR_NO_KERNEL_MAPPING;
	//	mtk_gem->dma_attrs |= DMA_ATTR_NO_WARN;
	/*
	 * ares: the display masters only address 32 bits.  Buffers allocated from
	 * high memory (e.g. PA 0x140b00000) are unreachable - OVL then reads a
	 * truncated address and the panel shows a flat white picture.  Constrain
	 * the DMA mask so allocations stay below 4 GiB.
	 */
	if (priv->dma_dev) {
		int mret = dma_set_mask_and_coherent(priv->dma_dev,
						     DMA_BIT_MASK(32));

		if (mret)
			DDPPR_ERR("32-bit dma mask failed: %d\n", mret);
	}

	if (ares_legacy_gem) {
	/*
	 * ares: display masters read physical memory and OVL's layer address
	 * register is 32 bits, so the buffer must live below 4 GiB.
	 *
	 * The bootloader framebuffer (0x77620000, 41.8 MiB) is idle while a DRM
	 * client owns the display and is the only region big enough for the two
	 * 10.37 MiB buffers a double buffering client needs - alloc_pages_exact
	 * (GFP_DMA32) cannot find 10 MiB contiguous down there on a booted
	 * system and the 15 MiB pool holds only one buffer.  Carving from it
	 * keeps both buffers scannable, which is what 4.19 effectively had: its
	 * client buffers never landed above 4 GiB.
	 */
	/*
	 * ares: the reserved window is the scanout budget, so take it first -
	 * both buffers of a double buffering client have to live in it.
	 */
	mtk_gem->ares_kind = ARES_GEM_POOL;
	mtk_gem->cookie = ares_pool_alloc(obj->size, &mtk_gem->dma_addr);
	if (mtk_gem->cookie) {
		mtk_gem->size = obj->size;
		if (alloc_kmap)
			mtk_gem->kvaddr = mtk_gem->cookie;
		return mtk_gem;
	}

	mtk_gem->ares_kind = ARES_GEM_FB;
	mtk_gem->cookie = ares_fb_alloc(dev, obj->size, &mtk_gem->dma_addr);
	if (mtk_gem->cookie) {
		mtk_gem->size = obj->size;
		if (alloc_kmap)
			mtk_gem->kvaddr = mtk_gem->cookie;
		if (mtk_gem->kvaddr)
			ares_buf_register(mtk_gem->dma_addr, mtk_gem->kvaddr,
					  obj->size);
		return mtk_gem;
	}

	mtk_gem->ares_kind = ARES_GEM_LOW;
	mtk_gem->cookie = ares_low_alloc(obj->size, &mtk_gem->dma_addr);
	if (mtk_gem->cookie) {
		mtk_gem->size = obj->size;
		if (alloc_kmap)
			mtk_gem->kvaddr = mtk_gem->cookie;
		if (mtk_gem->kvaddr)
			ares_buf_register(mtk_gem->dma_addr, mtk_gem->kvaddr,
					  obj->size);
		return mtk_gem;
	}

	}

	/*
	 * 4.19 behaviour: the DMA API is the only authority for the mapping.
	 * priv->dma_dev is the display master (DT: iommus + mediatek,larb +
	 * dma-ranges), so dma_addr is an MVA in the display IOMMU domain that
	 * mtk_crtc_enable_iommu_runtime() enables the larb/port for.  The
	 * physical location of the buffer is irrelevant, which is why 4.19 never
	 * had a >4 GiB problem.
	 */
	mtk_gem->cookie =
		mtk_gem_dma_alloc(priv->dma_dev, obj->size, &mtk_gem->dma_addr,
				GFP_KERNEL, mtk_gem->dma_attrs, __func__,
				__LINE__);
	mtk_gem->ares_kind = ARES_GEM_DMA;
	if (!mtk_gem->cookie) {
		DDPPR_ERR("failed to allocate %zx byte dma buffer", obj->size);
		ret = -ENOMEM;
		goto err_gem_free;
	}
	mtk_gem->size = obj->size;

	if (alloc_kmap)
		mtk_gem->kvaddr = mtk_gem->cookie;

	/*
	 * ares: register only once the kernel mapping exists.  This used to run
	 * before kvaddr was assigned, so a CMA buffer (physical address above
	 * 4 GiB, the one the 32-bit display masters cannot reach) never made it
	 * into the table.  mtk_ovl_layer_config() then found no source for its
	 * shadow blit, skipped it and left that unreachable address in the OVL
	 * layer register - a flat white frame on that flip.
	 */
	if (ares_legacy_gem && mtk_gem->kvaddr)
		ares_buf_register(mtk_gem->dma_addr, mtk_gem->kvaddr, obj->size);

	DRM_DEBUG_DRIVER("cookie = %p dma_addr = %pad size = %zu\n",
			 mtk_gem->cookie, &mtk_gem->dma_addr, mtk_gem->size);

	return mtk_gem;

err_gem_free:
	drm_gem_object_release(obj);
	kfree(mtk_gem);
	return ERR_PTR(ret);
}

void mtk_drm_gem_free_object(struct drm_gem_object *obj)
{
	struct mtk_drm_gem_obj *mtk_gem = to_mtk_gem_obj(obj);
	struct mtk_drm_private *priv = obj->dev->dev_private;

	if (mtk_gem->sg) {
		drm_prime_gem_destroy(obj, mtk_gem->sg);
	} else if (!mtk_gem->sec) {
		/*
		 * ares: release through the allocator that produced @cookie.
		 * Only the 4.19 dma_alloc_attrs() path owns a coherent area.
		 * Handing a scanout-pool (memremap'd) or a carve-out buffer to
		 * dma_free_attrs() made __iommu_dma_free() unmap and free pages
		 * it never allocated - "trying to free invalid coherent area"
		 * plus "BUG: Bad page state" - which corrupted the scanout
		 * memory and showed up as panel flicker / OVL underrun.
		 */
		switch (mtk_gem->ares_kind) {
		case ARES_GEM_POOL:
			/*
			 * the pool slice is also registered as a fixed low
			 * slice so mmap()/ares_is_low_mem() can find it;
			 * drop that bookkeeping too
			 */
			ares_pool_free(mtk_gem->cookie);
			ares_low_free(mtk_gem->cookie);
			break;
		case ARES_GEM_FB:
			/* carve-out of the bootloader framebuffer: mark the
			 * slot free, never free its pages
			 */
			ares_low_free(mtk_gem->cookie);
			break;
		case ARES_GEM_LOW:
			ares_low_free(mtk_gem->cookie);
			break;
		case ARES_GEM_DMA:
		default:
			if (mtk_gem->cookie)
				mtk_gem_dma_free(priv->dma_dev, obj->size,
						 mtk_gem->cookie,
						 mtk_gem->dma_addr,
						 mtk_gem->dma_attrs,
						 __func__, __LINE__);
			break;
		}
	}

#if defined(CONFIG_MTK_IOMMU_V2)
	/* No ion handle in dumb buffer */
	if (mtk_gem->handle && priv->client)
		mtk_drm_gem_ion_free_handle(priv->client, mtk_gem->handle,
				__func__, __LINE__);
	else if (!mtk_gem->is_dumb)
		DDPPR_ERR("invaild ion handle or client\n");
#endif

	/* release file pointer to gem object. */
	drm_gem_object_release(obj);

	kfree(mtk_gem);
}

int mtk_drm_gem_dumb_create(struct drm_file *file_priv, struct drm_device *dev,
			    struct drm_mode_create_dumb *args)
{
	struct mtk_drm_gem_obj *mtk_gem;
	int ret;

	/*
	 * ares: the vendor composer asks for bpp = 8 but then binds the buffer
	 * as RGB888 (3 bytes per pixel), so the allocation ends up a third of
	 * what the OVL reads.  The layer then walks off the end of the buffer
	 * and the panel shows whatever memory follows it - the colour noise.
	 *
	 * The pitch computed here is the one the composer passes back to
	 * AddFB2, so rounding the request up keeps the stride coherent for
	 * both the GPU and the OVL.
	 */
	if (args->bpp < 32)
		args->bpp = 32;

	args->pitch = DIV_ROUND_UP(args->width * args->bpp, 8);
	args->size = (__u64)args->pitch * (__u64)args->height;

	/* ares: the scanout buffer comes back ~3x too small, log the input */
	DDPPR_ERR("ARESDUMB: %s pid=%d %ux%u bpp=%u pitch=%u size=%llu\n",
		  current->comm, current->pid,
		  args->width, args->height, args->bpp, args->pitch,
		  (unsigned long long)args->size);

	/* ares: keep a kernel mapping so bring-up code can peek at pixels */
	mtk_gem = mtk_drm_gem_create(dev, args->size, true);
	if (IS_ERR(mtk_gem))
		return PTR_ERR(mtk_gem);

	/*
	 * allocate a id of idr table where the obj is registered
	 * and handle has the id what user can see.
	 */
	ret = drm_gem_handle_create(file_priv, &mtk_gem->base, &args->handle);
	if (ret)
		goto err_handle_create;

	/* drop reference from allocate - handle holds it now. */
	drm_gem_object_put(&mtk_gem->base);

	mtk_gem->is_dumb = 1;

	return 0;

err_handle_create:
	mtk_drm_gem_free_object(&mtk_gem->base);
	return ret;
}

int mtk_drm_gem_dumb_map_offset(struct drm_file *file_priv,
				struct drm_device *dev, uint32_t handle,
				uint64_t *offset)
{
	struct drm_gem_object *obj;
	int ret;

	obj = drm_gem_object_lookup(file_priv, handle);
	if (!obj) {
		DDPPR_ERR("failed to lookup gem object.\n");
		return -EINVAL;
	}

	ret = drm_gem_create_mmap_offset(obj);
	if (ret)
		goto out;

	*offset = drm_vma_node_offset_addr(&obj->vma_node);
	DRM_DEBUG_KMS("offset = 0x%llx\n", *offset);

out:
	drm_gem_object_put(obj);
	return ret;
}

static int mtk_drm_gem_object_mmap(struct drm_gem_object *obj,
				   struct vm_area_struct *vma)

{
	int ret;
	struct mtk_drm_gem_obj *mtk_gem = to_mtk_gem_obj(obj);
	struct mtk_drm_private *priv = obj->dev->dev_private;

	/*
	 * dma_alloc_attrs() allocated a struct page table for mtk_gem, so clear
	 * VM_PFNMAP flag that was set by drm_gem_mmap_obj()/drm_gem_mmap().
	 */
	vm_flags_clear(vma, VM_PFNMAP);
	vm_flags_set(vma, VM_DONTEXPAND);
	vma->vm_pgoff = 0;

	/* ares: low-memory buffers are plain contiguous pages */
	if (ares_is_low_mem(mtk_gem->cookie)) {
		vm_flags_set(vma, VM_PFNMAP | VM_DONTEXPAND);
		return remap_pfn_range(vma, vma->vm_start,
				       mtk_gem->dma_addr >> PAGE_SHIFT,
				       obj->size, vma->vm_page_prot);
	}

	ret = dma_mmap_attrs(priv->dma_dev, vma, mtk_gem->cookie,
			     mtk_gem->dma_addr, obj->size, mtk_gem->dma_attrs);

	return ret;
}

int mtk_drm_gem_mmap_buf(struct drm_gem_object *obj, struct vm_area_struct *vma)
{
	/* funcs->mmap (mtk_drm_gem_object_mmap) does the actual mapping */
	return drm_gem_mmap_obj(obj, obj->size, vma);
}

int mtk_drm_gem_mmap(struct file *filp, struct vm_area_struct *vma)
{
	/* drm_gem_mmap() -> drm_gem_mmap_obj() -> funcs->mmap */
	return drm_gem_mmap(filp, vma);
}

#if defined(CONFIG_MTK_IOMMU_V2)
struct ion_handle *mtk_gem_ion_import_dma_buf(struct ion_client *client,
		struct dma_buf *dmabuf, const char *name, int line)
{
	struct ion_handle *handle;

	DDPDBG("%s:%d client:0x%p, dma_buf=0x%p, name:%s, line:%d +\n",
		   __func__, __LINE__,
		   client,
		   dmabuf,
		   name,
		   line);
	DRM_MMP_EVENT_START(ion_import_dma, (unsigned long)client, line);
	handle = ion_import_dma_buf(client, dmabuf);

	DRM_MMP_EVENT_END(ion_import_dma, (unsigned long)handle->buffer,
			(unsigned long)dmabuf);
	DDPDBG("%s:%d handle:0x%p -\n",
		   __func__, __LINE__,
		   handle);

	return handle;
}

struct ion_handle *mtk_gem_ion_import_dma_fd(struct ion_client *client,
		int fd, const char *name, int line)
{
	struct ion_handle *handle;
	struct dma_buf *dmabuf;

	DDPDBG("%s:%d client:0x%p, fd=%d, name:%s, line:%d +\n",
		   __func__, __LINE__,
		   client,
		   fd,
		   name,
		   line);
	DRM_MMP_EVENT_START(ion_import_fd, (unsigned long)client, line);
	handle = ion_import_dma_buf_fd(client, fd);
	if (IS_ERR(handle)) {
		DDPPR_ERR("%s:%d dma_buf_get fail fd=%d ret=0x%p\n",
		       __func__, __LINE__, fd, handle);
		return ERR_CAST(handle);
	}

	dmabuf = dma_buf_get(fd);
	if (IS_ERR(dmabuf)) {
		DDPPR_ERR("%s:%d dma_buf_get fail fd=%d ret=0x%p\n",
		       __func__, __LINE__, fd, dmabuf);
		return ERR_CAST(dmabuf);
	}
	DRM_MMP_MARK(dma_get, (unsigned long)handle->buffer,
			(unsigned long)dmabuf);

	DRM_MMP_EVENT_END(ion_import_fd, (unsigned long)handle->buffer,
			(unsigned long)dmabuf);

	DRM_MMP_MARK(dma_put, (unsigned long)handle->buffer,
			(unsigned long)dmabuf);
	dma_buf_put(dmabuf);
	DDPDBG("%s:%d -\n",
		   __func__, __LINE__);

	return handle;
}

struct ion_client *mtk_drm_gem_ion_create_client(const char *name)
{
	struct ion_client *disp_ion_client = NULL;

	if (g_ion_device)
		disp_ion_client = ion_client_create(g_ion_device, name);
	else
		DDPPR_ERR("invalid g_ion_device\n");

	if (!disp_ion_client) {
		DDPPR_ERR("create ion client failed!\n");
		return NULL;
	}

	return disp_ion_client;
}

void mtk_drm_gem_ion_destroy_client(struct ion_client *client)
{
	if (!client) {
		DDPPR_ERR("invalid ion client!\n");
		return;
	}

	ion_client_destroy(client);
}

void mtk_drm_gem_ion_free_handle(struct ion_client *client,
	struct ion_handle *handle, const char *name, int line)
{
	if (!client) {
		DDPPR_ERR("invalid ion client!\n");
		DRM_MMP_MARK(ion_import_free, 0, 1);
		return;
	}
	if (!handle) {
		DDPPR_ERR("invalid ion handle!\n");
		DRM_MMP_MARK(ion_import_free, 0, 2);
		return;
	}

	DRM_MMP_EVENT_START(ion_import_free,
			    (unsigned long)handle->buffer, line);

	ion_free(client, handle);

	DRM_MMP_EVENT_END(ion_import_free, (unsigned long)client, line);
}

/**
 * Import ion handle and configure this buffer
 * @client
 * @fd ion shared fd
 * @return ion handle
 */
struct ion_handle *mtk_drm_gem_ion_import_handle(struct ion_client *client,
	int fd)
{
	struct ion_handle *handle = NULL;

	DDPDBG("%s:%d client:0x%p, fd=%d +\n",
		   __func__, __LINE__,
		   client,
		   fd);
	if (!client) {
		DDPPR_ERR("invalid ion client!\n");
		return handle;
	}
	handle = mtk_gem_ion_import_dma_fd(client, fd,
			__func__, __LINE__);
	if (IS_ERR(handle)) {
		DDPPR_ERR("import ion handle failed! fd:%d\n",
			fd);
		return NULL;
	}
	DDPDBG("%s:%d handle:0x%p -\n",
		   __func__, __LINE__,
		   handle);

	return handle;
}
#endif

/* Generate drm_gem_object from dma_buf which get from prime fd in DRM core
 * check drm_gem_prime_fd_to_handle
 */
struct drm_gem_object *
mtk_gem_prime_import(struct drm_device *dev, struct dma_buf *dma_buf)
{
	struct drm_gem_object *obj;
	struct mtk_drm_gem_obj *mtk_gem;// = to_mtk_gem_obj(obj);
#if defined(CONFIG_MTK_IOMMU_V2)
	struct mtk_drm_private *priv = dev->dev_private;
	struct ion_client *client;
	struct ion_handle *handle;

	DDPDBG("%s:%d dev:0x%p, dma_buf=0x%p +\n",
		   __func__, __LINE__,
		   dev,
		   dma_buf);

	client = priv->client;
	handle = mtk_gem_ion_import_dma_buf(client, dma_buf,
			__func__, __LINE__);
	if (IS_ERR(handle)) {
		DDPPR_ERR("ion import failed, client:0x%p, dmabuf:0x%p\n",
				client, dma_buf);
		return ERR_PTR(-EINVAL);
	}

#endif
	obj = drm_gem_prime_import(dev, dma_buf);
	ARES_MARK("ARESBUF: prime import size=%zu obj=%px ret=%ld\n",
		  dma_buf ? dma_buf->size : 0, obj, IS_ERR(obj) ? PTR_ERR(obj) : 0);
	if (IS_ERR(obj))
		return obj;

	mtk_gem = to_mtk_gem_obj(obj);
#if defined(CONFIG_MTK_IOMMU_V2)
	mtk_gem->handle = handle;

	DDPDBG("%s:%d client:0x%p, handle=0x%p obj:0x%p, gem:0x%p -\n",
		   __func__, __LINE__,
		   client,
		   handle,
		   obj,
		   mtk_gem);
#endif

	return obj;
}

/*
 * Allocate a sg_table for this GEM object.
 * Note: Both the table's contents, and the sg_table itself must be freed by
 *       the caller.
 * Returns a pointer to the newly allocated sg_table, or an ERR_PTR() error.
 */
struct sg_table *mtk_gem_prime_get_sg_table(struct drm_gem_object *obj)
{
	struct mtk_drm_gem_obj *mtk_gem = to_mtk_gem_obj(obj);
	struct mtk_drm_private *priv = obj->dev->dev_private;
	struct sg_table *sgt;
	int ret;

	DDPDBG("%s:%d obj:0x%p +\n",
		   __func__, __LINE__,
		   obj);

	sgt = kzalloc(sizeof(*sgt), GFP_KERNEL);
	if (!sgt) {
		DDPPR_ERR("%s:%d sgt alloc error\n",
			   __func__, __LINE__);
		return ERR_PTR(-ENOMEM);
	}

	/*
	 * ares: buffers carved out of the disp_scanout reservation are only
	 * reachable through the memremap cookie, and that address is not part
	 * of the kernel linear map.  dma_get_sgtable_attrs() derives the pages
	 * with virt_to_page(), so for those buffers it hands the importer
	 * (mali, through the dma-buf) a completely unrelated physical range -
	 * the GPU then renders somewhere else and the OVL scans a buffer that
	 * stays all zero (black panel).  The reservation is physically
	 * contiguous, so describe it with its physical address instead.
	 */
	if (mtk_gem->ares_kind == ARES_GEM_POOL ||
	    mtk_gem->ares_kind == ARES_GEM_FB) {
		ret = sg_alloc_table(sgt, 1, GFP_KERNEL);
		if (ret) {
			DDPPR_ERR("ares: sgt alloc failed %d\n", ret);
			kfree(sgt);
			return ERR_PTR(ret);
		}
		sg_set_page(sgt->sgl,
			    pfn_to_page(PFN_DOWN(mtk_gem->dma_addr)),
			    obj->size, 0);
		return sgt;
	}

	ret = dma_get_sgtable_attrs(priv->dma_dev, sgt, mtk_gem->cookie,
				    mtk_gem->dma_addr, obj->size,
				    mtk_gem->dma_attrs);
	if (ret) {
		DDPPR_ERR("failed to allocate sgt, %d\n", ret);
		kfree(sgt);
		return ERR_PTR(ret);
	}

	DDPDBG("%s:%d sgt:0x%p ret:%d -\n",
		   __func__, __LINE__,
		   sgt,
		   ret);

	return sgt;
}

struct drm_gem_object *
mtk_gem_prime_import_sg_table(struct drm_device *dev,
			      struct dma_buf_attachment *attach,
			      struct sg_table *sg)
{
	struct mtk_drm_gem_obj *mtk_gem;
	int ret;
	struct scatterlist *s;
	unsigned int i, last_len = 0, error_cnt = 0;
	dma_addr_t expected, last_iova = 0;

	DDPDBG("%s:%d dev:0x%p, attach:0x%p, sg:0x%p +\n",
			__func__, __LINE__,
			dev,
			attach,
			sg);
	mtk_gem = mtk_drm_gem_init(dev, attach->dmabuf->size);

	if (IS_ERR(mtk_gem)) {
		DDPPR_ERR("%s:%d mtk_gem error:0x%p\n",
				__func__, __LINE__,
				mtk_gem);
		return ERR_PTR(PTR_ERR(mtk_gem));
	}

	expected = sg_dma_address(sg->sgl);
	for_each_sg(sg->sgl, s, sg->nents, i) {
		if (sg_dma_address(s) != expected) {
			if (!error_cnt)
				DDPPR_ERR("sg_table is not contiguous %u\n",
					  sg->nents);
			DDPPR_ERR("exp:0x%llx,cur:0x%llx/%u,last:0x%llx+0x%x\n",
				  expected, sg_dma_address(s),
				  i, last_iova, last_len);
			if (error_cnt++ > 5)
				break;
		}
		last_iova = sg_dma_address(s);
		last_len = sg_dma_len(s);
		expected = sg_dma_address(s) + sg_dma_len(s);
	}
	if (error_cnt) {
		ret = -EINVAL;
		goto err_gem_free;
	}

	mtk_gem->sec = false;
	mtk_gem->dma_addr = sg_dma_address(sg->sgl);
	mtk_gem->size = attach->dmabuf->size;
	mtk_gem->sg = sg;

	DDPDBG("%s:%d sec:%d, addr:0x%llx, size:%ld, sg:0x%p -\n",
			__func__, __LINE__,
			mtk_gem->sec,
			mtk_gem->dma_addr,
			mtk_gem->size,
			mtk_gem->sg);

	return &mtk_gem->base;

err_gem_free:
	kfree(mtk_gem);
	return ERR_PTR(ret);
}

int mtk_gem_map_offset_ioctl(struct drm_device *drm, void *data,
			     struct drm_file *file_priv)
{
	struct drm_mtk_gem_map_off *args = data;

	return mtk_drm_gem_dumb_map_offset(file_priv, drm, args->handle,
					   &args->offset);
}

int mtk_gem_create_ioctl(struct drm_device *dev, void *data,
			 struct drm_file *file_priv)
{
//avoid security issue
#if 0
	struct mtk_drm_gem_obj *mtk_gem;
	struct drm_mtk_gem_create *args = data;
	int ret;

	DDPDBG("%s(), args->size %llu\n", __func__, args->size);
	if (args->size == 0) {
		DDPPR_ERR("%s(), invalid args->size %llu\n",
			  __func__, args->size);
		return 0;
	}

	mtk_gem = mtk_drm_gem_create(dev, args->size, false);
	if (IS_ERR(mtk_gem))
		return PTR_ERR(mtk_gem);

	/*
	 * allocate a id of idr table where the obj is registered
	 * and handle has the id what user can see.
	 */
	ret = drm_gem_handle_create(file_priv, &mtk_gem->base, &args->handle);
	if (ret)
		goto err_handle_create;

	/* drop reference from allocate - handle holds it now. */
	drm_gem_object_put(&mtk_gem->base);

	return 0;

err_handle_create:
	mtk_drm_gem_free_object(&mtk_gem->base);
	return ret;
#endif
	DDPPR_ERR("not supported!\n");
	return 0;
}

static void prepare_output_buffer(struct drm_device *dev,
				  struct drm_mtk_gem_submit *buf,
				  struct mtk_fence_buf_info *output_buf)
{

	if (!(mtk_drm_session_mode_is_decouple_mode(dev) &&
	      mtk_drm_session_mode_is_mirror_mode(dev))) {
		buf->interface_fence_fd = MTK_INVALID_FENCE_FD;
		buf->interface_index = 0;
		return;
	}

	/* create second fence for WDMA when decouple mirror mode */
	buf->layer_id = mtk_fence_get_interface_timeline_id();
	output_buf = mtk_fence_prepare_buf(dev, buf);
	if (output_buf) {
		buf->interface_fence_fd = output_buf->fence;
		buf->interface_index = output_buf->idx;
	} else {
		DDPPR_ERR("P+ FAIL /%s%d/L%d/e%d/fd%d/id%d/ffd%d\n",
			  mtk_fence_session_mode_spy(buf->session_id),
			  MTK_SESSION_DEV(buf->session_id), buf->layer_id,
			  buf->layer_en, buf->index, buf->fb_id, buf->fence_fd);
		buf->interface_fence_fd = MTK_INVALID_FENCE_FD;
		buf->interface_index = 0;
	}
}

int mtk_gem_submit_ioctl(struct drm_device *dev, void *data,
			 struct drm_file *file_priv)
{
	int ret = 0;
	struct drm_mtk_gem_submit *args = data;
	struct mtk_fence_buf_info *buf, *buf2 = NULL;

	if (args->type == MTK_SUBMIT_OUT_FENCE)
		args->layer_id = mtk_fence_get_output_timeline_id();

	if (args->layer_en) {
		buf = mtk_fence_prepare_buf(dev, args);
		if (buf != NULL) {
			args->fence_fd = buf->fence;
			args->index = buf->idx;
		} else {
			DDPPR_ERR("P+ FAIL /%s%d/L%d/e%d/fd%d/id%d/ffd%d\n",
				  mtk_fence_session_mode_spy(args->session_id),
				  MTK_SESSION_DEV(args->session_id),
				  args->layer_id, args->layer_en, args->fb_id,
				  args->index, args->fence_fd);
			args->fence_fd = MTK_INVALID_FENCE_FD; /* invalid fd */
			args->index = 0;
		}
		if (args->type == MTK_SUBMIT_OUT_FENCE)
			prepare_output_buffer(dev, args, buf2);
	} else {
		DDPPR_ERR("P+ FAIL /%s%d/l%d/e%d/fd%d/id%d/ffd%d\n",
			  mtk_fence_session_mode_spy(args->session_id),
			  MTK_SESSION_DEV(args->session_id), args->layer_id,
			  args->layer_en, args->fb_id, args->index,
			  args->fence_fd);
		args->fence_fd = MTK_INVALID_FENCE_FD; /* invalid fd */
		args->index = 0;
	}

	return ret;
}

int mtk_drm_sec_hnd_to_gem_hnd(struct drm_device *dev, void *data,
		struct drm_file *file_priv)
{
	struct drm_mtk_sec_gem_hnd *args = data;
	struct mtk_drm_gem_obj *mtk_gem_obj;
#ifdef CONFIG_MTK_SVP_ON_MTEE_SUPPORT
	int sec_buffer = 0;
#endif

	DDPDBG("%s:%d dev:0x%p, data:0x%p, priv:0x%p +\n",
		  __func__, __LINE__,
		  dev,
		  data,
		  file_priv);

	if (!drm_core_check_feature(dev, DRIVER_PRIME))
		return -EINVAL;

	mtk_gem_obj = kzalloc(sizeof(*mtk_gem_obj), GFP_KERNEL);
	if (!mtk_gem_obj)
		return -ENOMEM;

	mtk_gem_obj->sec = true;
#ifdef CONFIG_MTK_SVP_ON_MTEE_SUPPORT
	ion_fd2sec_type(args->sec_hnd/*ion_fd*/, &sec_buffer,
			&mtk_gem_obj->sec_id, (ion_phys_addr_t *)&mtk_gem_obj->dma_addr);
#else
	mtk_gem_obj->dma_addr = args->sec_hnd;
#endif

	drm_gem_private_object_init(dev, &mtk_gem_obj->base, 0);
	mtk_gem_obj->base.funcs = &mtk_drm_gem_funcs;
	drm_gem_handle_create(file_priv, &mtk_gem_obj->base, &args->gem_hnd);

	DDPDBG("%s:%d obj:0x%p, sec_hnd:%d, sec:%d, addr:0x%llx, sec_id:%d, gem_hnd:%d-\n",
		  __func__, __LINE__,
		  mtk_gem_obj,
		  args->sec_hnd,
		  mtk_gem_obj->sec,
		  mtk_gem_obj->dma_addr,
		  mtk_gem_obj->sec_id,
		  args->gem_hnd);

	drm_gem_object_put(&mtk_gem_obj->base);

	return 0;
}

