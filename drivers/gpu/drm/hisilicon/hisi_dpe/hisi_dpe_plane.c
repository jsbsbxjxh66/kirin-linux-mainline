// SPDX-License-Identifier: GPL-2.0-only
/*
 * HiSilicon Hi3670 DPE plane functions
 *
 * Copyright (c) 2024 HiSilicon Limited.
 */

#include <linux/delay.h>
#include <linux/platform_device.h>

#include <drm/drm_atomic_helper.h>
#include <drm/drm_atomic.h>
#include <drm/drm_crtc.h>
#include <drm/drm_fb_dma_helper.h>
#include <drm/drm_framebuffer.h>
#include <drm/drm_gem_dma_helper.h>
#include <drm/drm_plane_helper.h>
#include <drm/drm_print.h>

#include "hisi_dpe_drv.h"
#include "hisi_dpe_reg.h"

static const u32 hisi_dpe_formats[] = {
	DRM_FORMAT_RGB565,
	DRM_FORMAT_XRGB8888,
	DRM_FORMAT_ARGB8888,
	DRM_FORMAT_XBGR8888,
	DRM_FORMAT_ABGR8888,
	DRM_FORMAT_RGBA8888,
	DRM_FORMAT_BGRA8888,
	DRM_FORMAT_RGB888,
};

static int hisi_dpe_plane_atomic_check(struct drm_plane *plane,
				       struct drm_atomic_commit *state)
{
	struct drm_plane_state *new_state =
		drm_atomic_get_new_plane_state(state, plane);
	struct drm_framebuffer *fb = new_state->fb;
	struct drm_crtc *crtc = new_state->crtc;
	struct drm_crtc_state *crtc_state;

	if (!crtc || !fb)
		return 0;

	crtc_state = drm_atomic_get_crtc_state(state, crtc);
	if (IS_ERR(crtc_state))
		return PTR_ERR(crtc_state);

	if ((new_state->src_w >> 16) != new_state->crtc_w ||
	    (new_state->src_h >> 16) != new_state->crtc_h)
		return -EINVAL;

	if ((new_state->src_x >> 16) + (new_state->src_w >> 16) > fb->width ||
	    (new_state->src_y >> 16) + (new_state->src_h >> 16) > fb->height)
		return -EINVAL;

	/*
	 * The DMA engine addresses memory in 16-byte beats: OFT_X0 is
	 * (src_x * cpp) / 16 and STRIDE0 is pitch / 16. Both divisions
	 * truncate, so an unaligned start or pitch would silently shift the
	 * image. Userspace has to provide an aligned framebuffer; dumb
	 * buffers already pad the pitch to 64 bytes.
	 */
	if (((new_state->src_x >> 16) * fb->format->cpp[0]) % DMA_ALIGN_BYTES ||
	    fb->pitches[0] % DMA_ALIGN_BYTES)
		return -EINVAL;

	return 0;
}

/*
 * Program the complete primary-plane datapath: DMA channel D2 (MCTL RCH6),
 * DFC, MIF, AIF, OVL0 layer 0 and the MCTL channel/OVL registers.  Called
 * from atomic_update() and replayed by hisi_dpe_flush_work() once LDI/DSI are
 * actually running: MCTL video-mode channels only latch their shadow state on
 * a frame boundary, so a configuration written with LDI disabled never starts
 * the read channel (vendor does the equivalent writes from pan_display with
 * LDI already enabled).
 */
int hisi_dpe_plane_program(struct hisi_dpe_device *hisi_dpe)
{
	struct hisi_dpe_plane_params *p = &hisi_dpe->plane;
	const struct hisi_dpe_dfc_format *dfc_fmt;
	void __iomem *dma_base;
	void __iomem *ovl_base;
	void __iomem *dfc_base;
	void __iomem *mif_base;
	void __iomem *aif_base;

	if (!p->valid)
		return -EINVAL;

	dma_base = hisi_dpe->dss_base + DSS_RCH_D2_DMA_OFFSET;
	dfc_base = hisi_dpe->dss_base + DSS_RCH_D2_DFC_OFFSET;
	mif_base = hisi_dpe->dss_base + DSS_MIF_CH6_OFFSET;
	aif_base = hisi_dpe->dss_base + DSS_AIF0_CH6_OFFSET;
	ovl_base = hisi_dpe->dss_base + DSS_OVL0_OFFSET;

	/*
	 * Acquire the MCTL shadow-register mutex before touching any module
	 * register.  Wait for the hardware grant (MCTL_CTL_MUTEX_STATUS bit0);
	 * if it never grants, abort without writing so the active pipeline is
	 * not disturbed (writes outside the lock are dropped by the hardware).
	 */
	dpe_update_bits(hisi_dpe->dss_base + DSS_MCTRL_CTL0_OFFSET,
			MCTL_CTL_MUTEX, BIT(0), BIT(0));
	{
		void __iomem *mctl = hisi_dpe->dss_base + DSS_MCTRL_CTL0_OFFSET;
		int i;

		for (i = 0; i < 500; i++) {
			if (readl(mctl + MCTL_CTL_MUTEX_STATUS) & BIT(0))
				break;
			usleep_range(100, 200);
		}
		dev_info(&hisi_dpe->pdev->dev,
			 "MCTL mutex: granted=%d status=%x waited=%d\n",
			 i < 500, readl(mctl + MCTL_CTL_MUTEX_STATUS), i);
		if (i >= 500)
			return -ETIMEDOUT;
	}
	dpe_write(hisi_dpe->dss_base,
		  DSS_MCTRL_CTL0_OFFSET + MCTL_CTL_MUTEX_RCH6, 0x1);

	/*
	 * DMA channel reset: must come before programming the DFC sub-block.
	 * CH_REG_DEFAULT resets the whole RCH_D2 block including DFC, so
	 * writing DFC first (then pulsing the reset) zeroes DFC_DISP_SIZE /
	 * DFC_DISP_FMT and the channel produces no pixels.
	 */
	writel(0x1, dma_base + CH_REG_DEFAULT);
	writel(0x0, dma_base + CH_REG_DEFAULT);

	/*
	 * AIF (AXI interface) channel control: restore the bootloader snapshot
	 * with AXI_CHN0 selected (bit0 = 0) and the HS/LS credit settings
	 * unchanged, mirroring hisi_dss_aif_ch_set_reg() which writes the full
	 * snapshot every frame.
	 */
	writel(hisi_dpe->ch_defaults.aif_ch_ctl & ~BIT(0), aif_base + AIF_CH_CTL);
	writel(hisi_dpe->ch_defaults.aif_ch_hs, aif_base + AIF_CH_HS);
	writel(hisi_dpe->ch_defaults.aif_ch_ls, aif_base + AIF_CH_LS);

	/*
	 * MIF (memory interface) for read channel 6 (DMA D2).
	 */
	dpe_write(mif_base, MIF_CTRL0, 0x1);
	/*
	 * Use the non-MMU (physical address) path like the bootloader:
	 * MIF_CTRL1 bit5 = 1, bit19 = 0, preserving the bootloader's static
	 * 0x40200 bits (snapshotted at power-up).  We do not have a DSS SMMU
	 * page table configured.
	 */
	writel((hisi_dpe->ch_defaults.mif_ctrl1 & ~(BIT(5) | BIT(19))) | BIT(5),
	       mif_base + MIF_CTRL1);
	dpe_write(mif_base, MIF_CTRL2, 0x0);
	dpe_write(mif_base, MIF_CTRL3, 0x0);
	dpe_write(mif_base, MIF_CTRL4, 0x0);
	dpe_write(mif_base, MIF_CTRL5, 0x0);

	dfc_fmt = hisi_dpe_get_dfc_format(p->drm_fmt);
	if (dfc_fmt) {
		writel(DSS_HEIGHT(p->crtc_h) | (DSS_WIDTH(p->crtc_w) << 16),
		       dfc_base + DFC_DISP_SIZE);
		writel((p->cpp <= 2) ? 1 : 0, dfc_base + DFC_PIX_IN_NUM);
		writel((dfc_fmt->hw_format << 1) |
		       (dfc_fmt->rb_swap << 7),
		       dfc_base + DFC_DISP_FMT);
		writel(0x0, dfc_base + DFC_CLIP_CTL_HRZ);
		writel(0x0, dfc_base + DFC_CLIP_CTL_VRZ);
		writel(0x1, dfc_base + DFC_CTL_CLIP_EN);
		writel(0x1, dfc_base + DFC_ICG_MODULE);
		writel(0x0, dfc_base + DFC_DITHER_ENABLE);
		writel(0x0, dfc_base + DFC_PADDING_CTL);
		writel(hisi_dpe->ch_defaults.dfc_bitext,
		       dfc_base + DFC_BITEXT_CTL);
	}

	/* No source-rectangle masking, stretching or tiling on the primary plane */
	writel(0, dma_base + DMA_MASK0);
	writel(0, dma_base + DMA_MASK1);
	writel(0, dma_base + DMA_STRETCH_STRIDE0);
	writel(0, dma_base + DMA_TILE_SCRAM);

	{
		u32 x0 = p->src_x;
		u32 x1 = x0 + p->src_w - 1;

		writel(x0 * p->cpp / DMA_ALIGN_BYTES, dma_base + DMA_OFT_X0);
		writel(p->src_y, dma_base + DMA_OFT_Y0);
		writel(x1 * p->cpp / DMA_ALIGN_BYTES, dma_base + DMA_OFT_X1);
		writel(p->src_y + p->src_h - 1, dma_base + DMA_OFT_Y1);
	}
	writel(hisi_dpe->ch_defaults.dma_stretch_vrt,
	       dma_base + DMA_STRETCH_SIZE_VRT);
	{
		u32 ctrl = readl(dma_base + DMA_CTRL);

		ctrl &= ~(BIT(1) | (0x1f << 3) | BIT(8) | (0x7 << 9) |
			  BIT(12) | BIT(17));
		/* mmu_enable = 0 (physical address path), format in bits [7:3] */
		ctrl |= (p->hw_fmt << 3);
		writel(ctrl, dma_base + DMA_CTRL);
	}
	writel(p->addr, dma_base + DMA_DATA_ADDR0);
	writel(p->stride / DMA_ALIGN_BYTES, dma_base + DMA_STRIDE0);
	/*
	 * Restore the registers CH_REG_DEFAULT reset above and the ones the
	 * bootloader had already configured (vendor rdma_set_reg writes the
	 * whole snapshot).  CH_CTL keeps bits [15:12] = 0xf000 from the
	 * bootloader and only sets the enable bit; writing a bare 0x1 after a
	 * reset corrupts the channel.
	 */
	writel(hisi_dpe->ch_defaults.dma_ch_rd_shadow, dma_base + CH_RD_SHADOW);
	writel(hisi_dpe->ch_defaults.dma_buf_ctrl, dma_base + DMA_BUF_CTRL);
	writel(hisi_dpe->ch_defaults.dma_ch_ctl | BIT(0), dma_base + CH_CTL);

	/* OV8 block-level registers */
	writel(0x1, ovl_base + OV8_REG_DEFAULT);
	writel(0x0, ovl_base + OV8_REG_DEFAULT);
	writel(hisi_dpe->ch_defaults.ovl_blkdbg, ovl_base + OV8_BLOCK_DBG);
	writel(0x7FFF << 16, ovl_base + OV8_BLOCK_SIZE);

	/* OVL base */
	writel(0x00000000, ovl_base + OV_BG_COLOR_RGB);
	writel(hisi_dpe->ch_defaults.ovl_bg_a, ovl_base + OV_BG_COLOR_A);
	writel(DSS_HEIGHT(p->crtc_h) << 16 | DSS_WIDTH(p->crtc_w),
	       ovl_base + OV_SIZE);
	writel(0, ovl_base + OV_DST_STARTPOS);
	writel(DSS_HEIGHT(p->crtc_h) << 16 | DSS_WIDTH(p->crtc_w),
	       ovl_base + OV_DST_ENDPOS);
	writel(0x10001, ovl_base + OV_GCFG);

	/* OVL layer 0 */
	writel(0, ovl_base + OV_LAYER0_POS);
	writel(DSS_HEIGHT(p->crtc_y + p->crtc_h) << 16 |
	       DSS_WIDTH(p->crtc_x + p->crtc_w),
	       ovl_base + OV_LAYER0_SIZE);
	writel(OV_LAYER0_ALPHA_MODE_BLEND,
	       ovl_base + OV_LAYER0_ALPHA_MODE);
	writel(hisi_dpe->ch_defaults.ovl_alpha_a,
	       ovl_base + OV_LAYER0_ALPHA_A);
	writel(0, ovl_base + OV_LAYER0_PATTERN_RGB);
	writel(BIT_OVL_LAYER_ENABLE, ovl_base + OV_LAYER0_CFG);
	writel(p->crtc_y << 16 | p->crtc_x,
	       ovl_base + OV_LAYER0_PSPOS);
	writel(hisi_dpe->ch_defaults.ovl_pepos,
	       ovl_base + OV_LAYER0_PEPOS);

	/* Route read channel D2 (6) to OVL0 layer 0 */
	dpe_update_bits(hisi_dpe->dss_base,
			DSS_MCTRL_SYS_OFFSET + MCTL_RCH_OV0_SEL,
			0xff, 0x6e);

	/* MCTL mutexes */
	dpe_write(hisi_dpe->dss_base,
		  DSS_MCTRL_CTL0_OFFSET + MCTL_CTL_MUTEX_ITF, 0x1);
	dpe_write(hisi_dpe->dss_base,
		  DSS_MCTRL_CTL0_OFFSET + MCTL_CTL_MUTEX_DBUF, 0x1);
	dpe_write(hisi_dpe->dss_base,
		  DSS_MCTRL_CTL0_OFFSET + MCTL_CTL_MUTEX_OV, 0x1);

	/* RCH6 output enable / start line / channel flush handshake */
	dpe_write(hisi_dpe->dss_base,
		  DSS_MCTRL_SYS_OFFSET + MCTL_RCH6_OV_OEN, 0x102);
	dpe_write(hisi_dpe->dss_base,
		  DSS_MCTRL_SYS_OFFSET + MCTL_RCH6_STARTY, 0x0);
	dpe_write(hisi_dpe->dss_base, DSS_MCTRL_SYS_OFFSET + MCTL_RCH6_FLUSH_EN,
		  0x1);

	dpe_write(hisi_dpe->dss_base, DSS_MCTRL_CTL0_OFFSET + MCTL_CTL_TOP, 0x2);
	dpe_write(hisi_dpe->dss_base, DSS_MCTRL_CTL0_OFFSET + MCTL_CTL_DBG,
		  0xB13A00);

	/*
	 * Request the MCTL flush handshake for OVL0 (vendor: ov_flush_en=0xd)
	 * so the hardware commits the staged shadow configuration to the
	 * active registers on unlock, then release the mutex.
	 */
	dpe_write(hisi_dpe->dss_base, DSS_MCTRL_SYS_OFFSET + MCTL_OV0_FLUSH_EN,
		  0xd);
	dpe_update_bits(hisi_dpe->dss_base + DSS_MCTRL_CTL0_OFFSET,
			MCTL_CTL_MUTEX, BIT(0), 0);

	dev_info(&hisi_dpe->pdev->dev,
		 "after unlock: ADDR=%x CH_CTL=%x FL=%x/%x FLST=%x MUTEX=%x MUTEXST=%x\n",
		 readl(dma_base + DMA_DATA_ADDR0), readl(dma_base + CH_CTL),
		 readl(hisi_dpe->dss_base + DSS_MCTRL_SYS_OFFSET + MCTL_RCH6_FLUSH_EN),
		 readl(hisi_dpe->dss_base + DSS_MCTRL_SYS_OFFSET + MCTL_OV0_FLUSH_EN),
		 readl(hisi_dpe->dss_base + DSS_MCTRL_CTL0_OFFSET + MCTL_CTL_FLUSH_STATUS),
		 readl(hisi_dpe->dss_base + DSS_MCTRL_CTL0_OFFSET + MCTL_CTL_MUTEX),
		 readl(hisi_dpe->dss_base + DSS_MCTRL_CTL0_OFFSET + MCTL_CTL_MUTEX_STATUS));

	/* Vendor single_frame_update(): re-write LDI_EN after the unlock. */
	dpe_update_bits(hisi_dpe->dss_base, DSS_LDI0_OFFSET + LDI_CTRL,
			LDI_EN, LDI_EN);
	return 0;
}

static bool hisi_dpe_plane_same(const struct hisi_dpe_plane_params *a,
				const struct hisi_dpe_plane_params *b)
{
	return a->valid == b->valid && a->addr == b->addr &&
	       a->stride == b->stride && a->drm_fmt == b->drm_fmt &&
	       a->hw_fmt == b->hw_fmt && a->cpp == b->cpp &&
	       a->src_x == b->src_x && a->src_y == b->src_y &&
	       a->src_w == b->src_w && a->src_h == b->src_h &&
	       a->crtc_x == b->crtc_x && a->crtc_y == b->crtc_y &&
	       a->crtc_w == b->crtc_w && a->crtc_h == b->crtc_h;
}

static void hisi_dpe_plane_atomic_update(struct drm_plane *plane,
					 struct drm_atomic_commit *state)
{
	struct drm_plane_state *new_state =
		drm_atomic_get_new_plane_state(state, plane);
	struct hisi_dpe_device *hisi_dpe =
		to_hisi_dpe_crtc(new_state->crtc);
	struct drm_framebuffer *fb = new_state->fb;
	struct drm_gem_dma_object *obj;
	u32 stride, addr, fmt;

	if (!fb || !new_state->crtc)
		return;

	if (!hisi_dpe->power_on) {
		int ret = hisi_dpe_power_up(hisi_dpe);

		if (ret) {
			DRM_ERROR("failed to power up DPE\n");
			return;
		}
	}

	obj = drm_fb_dma_get_gem_obj(fb, 0);
	if (!obj) {
		DRM_ERROR("failed to get GEM object\n");
		return;
	}

	stride = fb->pitches[0];
	addr = obj->dma_addr + (new_state->src_y >> 16) * stride;
	fmt = hisi_dpe_get_hw_format(fb->format->format);

	hisi_dpe->plane.addr = addr;
	hisi_dpe->plane.stride = stride;
	hisi_dpe->plane.drm_fmt = fb->format->format;
	hisi_dpe->plane.hw_fmt = fmt;
	hisi_dpe->plane.cpp = fb->format->cpp[0];
	hisi_dpe->plane.src_x = new_state->src_x >> 16;
	hisi_dpe->plane.src_y = new_state->src_y >> 16;
	hisi_dpe->plane.src_w = new_state->src_w >> 16;
	hisi_dpe->plane.src_h = new_state->src_h >> 16;
	hisi_dpe->plane.crtc_x = new_state->crtc_x;
	hisi_dpe->plane.crtc_y = new_state->crtc_y;
	hisi_dpe->plane.crtc_w = new_state->crtc_w;
	hisi_dpe->plane.crtc_h = new_state->crtc_h;
	hisi_dpe->plane.valid = true;

	/*
	 * The first commit runs before the CRTC/bridges are enabled (LDI is
	 * still off), so MCTL has no frame boundary to commit on.  Defer the
	 * hardware programming to hisi_dpe_flush_work(), which replays it once
	 * LDI/DSI/panel are live.  Later commits program the pipeline directly.
	 */
	if (hisi_dpe->display_live) {
		if (!hisi_dpe->programmed_valid ||
		    !hisi_dpe_plane_same(&hisi_dpe->plane,
					 &hisi_dpe->programmed)) {
			if (!hisi_dpe_plane_program(hisi_dpe)) {
				hisi_dpe->programmed = hisi_dpe->plane;
				hisi_dpe->programmed_valid = true;
			}
		}
	}

	dev_info_once(&hisi_dpe->pdev->dev,
		      "plane: %ux%u fmt=%08x addr=%08x stride=%u\n",
		      fb->width, fb->height, fb->format->format, addr, stride);
}

void hisi_dpe_plane_disable(struct hisi_dpe_device *hisi_dpe)
{
	hisi_dpe->plane.valid = false;
	hisi_dpe->display_live = false;
	hisi_dpe->programmed_valid = false;
	if (!READ_ONCE(hisi_dpe->power_on))
		return;

	/* Disable OV layer 0 */
	writel(0, hisi_dpe->dss_base + DSS_OVL0_OFFSET + OV_LAYER0_CFG);

	/* Disable DMA channel without losing the bootloader's CH_CTL bits */
	dpe_update_bits(hisi_dpe->dss_base, DSS_RCH_D2_DMA_OFFSET + CH_CTL,
			BIT(0), 0);
}

static void hisi_dpe_plane_atomic_disable(struct drm_plane *plane,
					  struct drm_atomic_commit *state)
{
	struct drm_plane_state *old_state =
		drm_atomic_get_old_plane_state(state, plane);

	/*
	 * commit_tail() has already swapped the new state into plane->state,
	 * so plane->state->crtc is NULL here and cannot be used to find the
	 * DSS instance. The old state still points at the CRTC being
	 * disabled; without it the DMA channel and OVL layer are never
	 * stopped when only the plane is turned off while the CRTC stays on.
	 */
	if (!old_state || !old_state->crtc)
		return;

	DRM_DEBUG_ATOMIC("plane disable\n");
	hisi_dpe_plane_disable(to_hisi_dpe_crtc(old_state->crtc));
}

static const struct drm_plane_helper_funcs hisi_dpe_plane_helper_funcs = {
	.atomic_check = hisi_dpe_plane_atomic_check,
	.atomic_update = hisi_dpe_plane_atomic_update,
	.atomic_disable = hisi_dpe_plane_atomic_disable,
};

static struct drm_plane_funcs hisi_dpe_plane_funcs = {
	.update_plane	= drm_atomic_helper_update_plane,
	.disable_plane	= drm_atomic_helper_disable_plane,
	.destroy	= drm_plane_cleanup,
	.reset		= drm_atomic_helper_plane_reset,
	.atomic_duplicate_state = drm_atomic_helper_plane_duplicate_state,
	.atomic_destroy_state	= drm_atomic_helper_plane_destroy_state,
};

int hisi_dpe_plane_init(struct drm_device *drm,
			struct hisi_dpe_device *hisi_dpe)
{
	int ret;

	ret = drm_universal_plane_init(drm, &hisi_dpe->primary,
				       1,
				       &hisi_dpe_plane_funcs,
				       hisi_dpe_formats,
				       ARRAY_SIZE(hisi_dpe_formats),
				       NULL,
				       DRM_PLANE_TYPE_PRIMARY, NULL);
	if (ret) {
		DRM_ERROR("failed to init primary plane\n");
		return ret;
	}

	drm_plane_helper_add(&hisi_dpe->primary,
			     &hisi_dpe_plane_helper_funcs);

	return 0;
}
