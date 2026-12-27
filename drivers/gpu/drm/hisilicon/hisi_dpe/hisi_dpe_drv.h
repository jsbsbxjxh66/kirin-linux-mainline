/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * HiSilicon Hi3670 DPE (Display Processing Engine) DRM driver
 *
 * Copyright (c) 2024 HiSilicon Limited.
 */

#ifndef __HISI_DPE_DRV_H__
#define __HISI_DPE_DRV_H__

#include <linux/io.h>
#include <linux/completion.h>
#include <linux/mutex.h>
#include <linux/workqueue.h>
#include <drm/drm_device.h>
#include <drm/drm_plane.h>
#include <drm/drm_crtc.h>
#include <drm/drm_encoder.h>
#include <drm/drm_connector.h>

#define HISI_DPE_MAX_PLANE	4
#define HISI_DPE_MAX_CRTC	1
#define HISI_DPE_MAX_ENCODER	1
#define HISI_DPE_MAX_CONNECTOR	1

/* Clock indices */
enum hisi_dpe_clk {
	HISI_DPE_CLK_AXI = 0,
	HISI_DPE_CLK_PCLK_DSS,
	HISI_DPE_CLK_PRI,
	HISI_DPE_CLK_PXL0,
	HISI_DPE_CLK_MMBUF,
	HISI_DPE_CLK_PCLK_MMBUF,
	HISI_DPE_CLK_DPHY0_REF,
	HISI_DPE_CLK_DPHY0_CFG,
	HISI_DPE_CLK_PCLK_DSI0,
	HISI_DPE_CLK_MAX
};

/*
 * Channel 6 (DMA D2) register values captured from the bootloader before we
 * touch the block.  Vendor snapshots these at probe and writes them back on
 * every frame (hisi_dss_rdma_init/aif_init/mif_init); the non-zero fields
 * (notably CH_CTL bits [15:12] = 0xf000 and AIF credit/handshake settings)
 * must survive the per-frame CH_REG_DEFAULT reset pulse.
 */
struct hisi_dpe_ch_defaults {
	bool valid;
	u32 dma_ch_ctl;
	u32 dma_ch_rd_shadow;
	u32 dma_buf_ctrl;
	u32 dma_stretch_vrt;
	u32 aif_ch_ctl;
	u32 aif_ch_hs;
	u32 aif_ch_ls;
	u32 mif_ctrl1;
	u32 dfc_bitext;
	u32 ovl_blkdbg;
	u32 ovl_bg_a;
	u32 ovl_alpha_a;
	u32 ovl_pepos;
};

struct hisi_dpe_plane_params {
	u32 addr;
	u32 stride;
	u32 drm_fmt;
	u32 hw_fmt;
	u32 cpp;
	u32 src_x, src_y, src_w, src_h;
	u32 crtc_x, crtc_y, crtc_w, crtc_h;
	bool valid;
};

struct hisi_dpe_device {
	struct drm_device drm;
	struct platform_device *pdev;

	void __iomem *dss_base;
	void __iomem *peri_crg_base;
	void __iomem *sctrl_base;
	void __iomem *pctrl_base;
	void __iomem *noc_dss_base;
	void __iomem *mmbuf_crg_base;
	void __iomem *pmctrl_base;
	void __iomem *media_crg_base;

	struct clk *clks[HISI_DPE_CLK_MAX];
	struct reset_control *rst;

	int irq;
	bool power_on;
	u32 underflow_count;
	/* Re-triggers the MCTL flush once the DSI/panel bridge is live */
	struct delayed_work flush_work;
	/* Signalled from the IRQ handler on LDI VACTIVE0_START */
	struct completion frame_done;
	u32 vactive_seq;
	/* Bootloader channel defaults, written back on each plane program */
	struct hisi_dpe_ch_defaults ch_defaults;
	/* True once the plane has been programmed with LDI running */
	bool display_live;
	/* Last programmed primary-plane geometry, replayed once LDI runs */
	struct hisi_dpe_plane_params plane;
	struct hisi_dpe_plane_params programmed;
	bool programmed_valid;
	/*
	 * Serialises hisi_dpe_power_up() / hisi_dpe_power_down(). Two atomic
	 * commits that disagree about whether the CRTC is active would
	 * otherwise interleave clk_prepare_enable() with clk_disable_unprepare().
	 * Readers that cannot sleep (enable_vblank runs with vbl_lock held and
	 * IRQs off) use READ_ONCE() on power_on instead of taking this.
	 */
	struct mutex power_lock;

	/* DRM objects */
	struct drm_crtc crtc;
	struct drm_plane primary;
	struct drm_encoder encoder;
	struct drm_connector connector;
	struct drm_bridge *bridge;

	/* Hardware context */
	void *hw_ctx;
};

#define to_hisi_dpe_crtc(c) \
	container_of(c, struct hisi_dpe_device, crtc)

#define to_hisi_dpe_plane(p) \
	container_of(p, struct hisi_dpe_device, primary)

/* DPE operations callbacks */
struct hisi_dpe_funcs {
	int (*init)(struct hisi_dpe_device *hisi_dpe);
	void (*deinit)(struct hisi_dpe_device *hisi_dpe);
	int (*power_on)(struct hisi_dpe_device *hisi_dpe);
	void (*power_off)(struct hisi_dpe_device *hisi_dpe);
	int (*set_mode)(struct hisi_dpe_device *hisi_dpe,
			struct drm_display_mode *mode);
	void (*enable)(struct hisi_dpe_device *hisi_dpe);
	void (*disable)(struct hisi_dpe_device *hisi_dpe);
	void (*flush)(struct hisi_dpe_device *hisi_dpe);
};

/* Platform data from device tree */
struct hisi_dpe_plat_data {
	const struct hisi_dpe_funcs *funcs;
	u32 num_planes;
};

/* Format mapping table */
struct hisi_dpe_format {
	u32 drm_format;
	u32 hw_format;
};

/*
 * DFC (display format converter) mapping: the DFC block has its own pixel
 * format encoding, distinct from the DMA block's, plus an R/B channel swap
 * bit for the byte orders the hardware format alone cannot express.
 */
struct hisi_dpe_dfc_format {
	u32 drm_format;
	u32 hw_format;
	u32 rb_swap;
};

/* Read/write helpers */
static inline u32 dpe_read(void __iomem *base, u32 reg)
{
	return readl(base + reg);
}

static inline void dpe_write(void __iomem *base, u32 reg, u32 val)
{
	writel(val, base + reg);
}

static inline void dpe_update_bits(void __iomem *base, u32 reg,
				   u32 mask, u32 val)
{
	u32 tmp;

	tmp = readl(base + reg);
	tmp = (tmp & ~mask) | (val & mask);
	writel(tmp, base + reg);
}

extern const struct hisi_dpe_funcs dpe_funcs;
extern const struct hisi_dpe_plat_data hi3670_dpe_plat_data;

/* Core functions */
int hisi_dpe_plane_init(struct drm_device *drm,
			struct hisi_dpe_device *hisi_dpe);
void hisi_dpe_plane_disable(struct hisi_dpe_device *hisi_dpe);
int hisi_dpe_plane_program(struct hisi_dpe_device *hisi_dpe);
void hisi_dpe_dump_extended(struct hisi_dpe_device *hisi_dpe, const char *tag);

/* Clock functions */
int hisi_dpe_clk_init(struct hisi_dpe_device *hisi_dpe);
int hisi_dpe_clk_enable(struct hisi_dpe_device *hisi_dpe);
void hisi_dpe_clk_disable(struct hisi_dpe_device *hisi_dpe);
int hisi_dpe_clk_set_rate(struct hisi_dpe_device *hisi_dpe, unsigned long rate);

/* LDI functions */
void hisi_dpe_ldi_set_mode(struct hisi_dpe_device *hisi_dpe,
			   struct drm_display_mode *mode);
void hisi_dpe_ldi_enable(struct hisi_dpe_device *hisi_dpe);
void hisi_dpe_ldi_disable(struct hisi_dpe_device *hisi_dpe);

/* Power management */
int hisi_dpe_power_up(struct hisi_dpe_device *hisi_dpe);
void hisi_dpe_power_down(struct hisi_dpe_device *hisi_dpe);

/* Format mapping */
u32 hisi_dpe_get_hw_format(u32 drm_format);
const struct hisi_dpe_dfc_format *hisi_dpe_get_dfc_format(u32 drm_format);

#endif /* __HISI_DPE_DRV_H__ */
