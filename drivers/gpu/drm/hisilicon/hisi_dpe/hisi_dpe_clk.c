// SPDX-License-Identifier: GPL-2.0-only
/*
 * HiSilicon Hi3670 DPE clock management
 *
 * Copyright (c) 2024 HiSilicon Limited.
 */

#include <linux/clk.h>
#include <linux/device.h>
#include <linux/platform_device.h>
#include <linux/reset.h>

#include "hisi_dpe_drv.h"
#include "hisi_dpe_reg.h"
#include "hisi_dpe_dsi_reg.h"

static const char * const hisi_dpe_clk_names[] = {
	[HISI_DPE_CLK_AXI] = "dss_axi_clk",
	[HISI_DPE_CLK_PCLK_DSS] = "dss_pclk_dss_clk",
	[HISI_DPE_CLK_PRI] = "dss_pri_clk",
	[HISI_DPE_CLK_PXL0] = "dss_pxl0_clk",
	[HISI_DPE_CLK_MMBUF] = "dss_mmbuf_clk",
	[HISI_DPE_CLK_PCLK_MMBUF] = "dss_pclk_mmbuf",
	[HISI_DPE_CLK_DPHY0_REF] = "dss_dphy0_ref_clk",
	[HISI_DPE_CLK_DPHY0_CFG] = "dss_dphy0_cfg_clk",
	[HISI_DPE_CLK_PCLK_DSI0] = "dss_pclk_dsi0_clk",
};

/* Enable inner clock gating (from Android dss_lp_set_reg + dss_inner_clk_pdp_enable) */
static void hisi_dpe_inner_clk_enable(void __iomem *dss_base)
{
	/* Core AXI / MMBUF clock select */
	writel(0x00000001, dss_base + GLB_MODULE_CLK_SEL);

	/* VBIF AIF module clock select */
	writel(0x00000000, dss_base + DSS_VBIF0_AIF + AIF_MODULE_CLK_SEL);
	writel(0x00000000, dss_base + DSS_VBIF1_AIF + AIF_MODULE_CLK_SEL);

	/* CMD list clock */
	writel(0x00000000, dss_base + DSS_CMDLIST_OFFSET + CMD_CLK_SEL);

	/* VBIF AIF clock select */
	writel(0x00000000, dss_base + DSS_VBIF0_AIF + AIF_CLK_SEL0);
	writel(0x00000000, dss_base + DSS_VBIF0_AIF + AIF_CLK_SEL1);

	/* SMMU low power */
	writel(0x00000001, dss_base + DSS_SMMU_OFFSET + SMMU_LP_CTRL);

	/*
	 * DSS SMMU: force global bypass (SMMU_SCR bit 0). Android *clears*
	 * that bit ("global bypass cancel", hisi_dss_smmu_on() in
	 * hisi_overlay_utils_kirin970.c:944) and then points TTBR0 at its own
	 * page table and programs per-channel stream IDs. This port does none
	 * of that - the DTS carries no "iommus" property on the dpe node, so
	 * drm_gem_dma_helper hands the DMA a physical address. Leaving the
	 * bypass bit to whatever the bootloader left behind would make that
	 * assumption depend on the boot chain, so set it explicitly: bit 0 = 1
	 * makes the SMMU forward addresses untranslated. Only bit 0 is touched;
	 * the PTW/outstanding/cache fields keep their current values.
	 */
	dpe_update_bits(dss_base + DSS_SMMU_OFFSET, SMMU_SCR, BIT(0), BIT(0));

	/* VBIF1 AIF clock select (MMBUF) */
	writel(0x00000000, dss_base + DSS_VBIF1_AIF + AIF_CLK_SEL0);
	writel(0x00000000, dss_base + DSS_VBIF1_AIF + AIF_CLK_SEL1);

	/* MIF clock control */
	writel(0x00000001, dss_base + DSS_MIF_OFFSET + MIF_CLK_CTL);

	/*
	 * MCTL0 must be enabled before the first plane configuration writes
	 * its mutex/flush/channel registers. Vendor hisi_dss_mctl_on() does
	 * this before the initial frame config, while DRM commit_planes runs
	 * before CRTC atomic_enable where we used to set it.
	 */
	writel(0x00000001, dss_base + DSS_MCTRL_CTL0_OFFSET + MCTL_CTL_EN);
	writel(0x00000001, dss_base + DSS_MCTRL_CTL0_OFFSET + MCTL_CTL_MUTEX_ITF);
	writel(0x00B13A00, dss_base + DSS_MCTRL_CTL0_OFFSET + MCTL_CTL_DBG);
	writel(0x00000002, dss_base + DSS_MCTRL_CTL0_OFFSET + MCTL_CTL_TOP);

	/*
	 * AFBC decode/encode clock gates. Android's dss_lp_set_reg() writes
	 * these to 0 first and then to 0x0c in the channel section
	 * (hisi_dpe_utils_kirin970.c:563-569 then :577-597), so the net
	 * runtime value is 0x0c; they end up gated-off only transiently.
	 * Leaving them at their reset value keeps the compression block on a
	 * clock that is not selected, which is exactly the "half-gated channel"
	 * failure mode this sequence exists to avoid.
	 */
	writel(0x0000000c,
	       dss_base + DSS_RCH_VG0_DMA_OFFSET + FBCD_CREG_FBCD_CTRL_GATE);
	writel(0x0000000c,
	       dss_base + DSS_RCH_VG1_DMA_OFFSET + FBCD_CREG_FBCD_CTRL_GATE);
	writel(0x0000000c,
	       dss_base + DSS_RCH_G0_DMA_OFFSET + FBCD_CREG_FBCD_CTRL_GATE);
	writel(0x0000000c,
	       dss_base + DSS_RCH_G1_DMA_OFFSET + FBCD_CREG_FBCD_CTRL_GATE);
	writel(0x0000000c,
	       dss_base + DSS_RCH_D0_DMA_OFFSET + FBCD_CREG_FBCD_CTRL_GATE);
	writel(0x0000000c, dss_base + DSS_WCH0_FBCE_CREG_CTRL_GATE);
	writel(0x0000000c, dss_base + DSS_WCH1_FBCE_CREG_CTRL_GATE);

	/*
	 * MIF block enable. hisi_dss_mif_on() enables the MIF block itself
	 * (MIF_ENABLE at DSS_MIF_OFFSET) and then each channel's MIF_CTRL0; the
	 * per-channel part is done per-frame in hisi_dpe_plane_atomic_update().
	 * MIF_ENABLE is the block-level gate, so it belongs here with the other
	 * DPE-internal clock gating rather than in the plane path.
	 */
	writel(0x00000001, dss_base + DSS_MIF_OFFSET + MIF_ENABLE);

	/* MCTL clock selects */
	writel(0x00000000, dss_base + DSS_MCTRL_CTL0_OFFSET + MCTL_CTL_CLK_SEL);
	writel(0x00000000, dss_base + DSS_MCTRL_CTL1_OFFSET + MCTL_CTL_CLK_SEL);
	writel(0x00000000, dss_base + DSS_MCTRL_CTL2_OFFSET + MCTL_CTL_CLK_SEL);
	writel(0x00000000, dss_base + DSS_MCTRL_CTL3_OFFSET + MCTL_CTL_CLK_SEL);
	writel(0x00000000, dss_base + DSS_MCTRL_CTL4_OFFSET + MCTL_CTL_CLK_SEL);
	writel(0x00000000, dss_base + DSS_MCTRL_CTL5_OFFSET + MCTL_CTL_CLK_SEL);
	writel(0x00000000, dss_base + DSS_MCTRL_SYS_OFFSET + MCTL_MCTL_CLK_SEL);
	writel(0x00000000, dss_base + DSS_MCTRL_SYS_OFFSET + MCTL_MOD_CLK_SEL);

	/* Channel clock selects */
	writel(0x00000000, dss_base + DSS_RCH_VG0_DMA_OFFSET + CH_CLK_SEL);
	writel(0x00000000, dss_base + DSS_RCH_VG1_DMA_OFFSET + CH_CLK_SEL);
	writel(0x00000000, dss_base + DSS_RCH_VG2_DMA_OFFSET + CH_CLK_SEL);
	writel(0x00000000, dss_base + DSS_RCH_G0_DMA_OFFSET + CH_CLK_SEL);
	writel(0x00000000, dss_base + DSS_RCH_G1_DMA_OFFSET + CH_CLK_SEL);
	writel(0x00000000, dss_base + DSS_RCH_D2_DMA_OFFSET + CH_CLK_SEL);
	writel(0x00000000, dss_base + DSS_RCH_D3_DMA_OFFSET + CH_CLK_SEL);
	writel(0x00000000, dss_base + DSS_RCH_D0_DMA_OFFSET + CH_CLK_SEL);
	writel(0x00000000, dss_base + DSS_RCH_D1_DMA_OFFSET + CH_CLK_SEL);
	writel(0x00000000, dss_base + DSS_WCH0_DMA_OFFSET + CH_CLK_SEL);
	writel(0x00000000, dss_base + DSS_WCH1_DMA_OFFSET + CH_CLK_SEL);

	/* OVL clock selects */
	writel(0x00000000, dss_base + DSS_OVL0_OFFSET + OV8_CLK_SEL);
	writel(0x00000000, dss_base + DSS_OVL1_OFFSET + OV8_CLK_SEL);
	writel(0x00000000, dss_base + DSS_OVL2_OFFSET + OV8_CLK_SEL);
	writel(0x00000000, dss_base + DSS_OVL3_OFFSET + OV2_CLK_SEL);

	/* Global memory control */
	writel(0x02605550, dss_base + GLB_DSS_MEM_CTRL);

	/* PDP (Primary Display Path) inner clock select */
	writel(0xffffff06, dss_base + DSS_LDI0_OFFSET + LDI_MODULE_CLK_SEL);
	writel(0x00000000, dss_base + DSS_HI_ACE_OFFSET + DPE_RAMCLK_FUNC);
	writel(0x00000400, dss_base + DSS_DPP_OFFSET + DPP_CLK_SEL);
	writel(0x00000000, dss_base + DSS_IFBC_OFFSET + IFBC_CLK_SEL);
	writel(0x00000000, dss_base + DSS_DSC_OFFSET + DSC_CLK_SEL);
	writel(0x00000000, dss_base + DSS_LDI0_OFFSET + LDI_CLK_SEL);
	writel(0x00000000, dss_base + DSS_DBUF0_OFFSET + DBUF_CLK_SEL);
}

int hisi_dpe_clk_init(struct hisi_dpe_device *hisi_dpe)
{
	struct device *dev = &hisi_dpe->pdev->dev;
	int i, ret;

	for (i = 0; i < HISI_DPE_CLK_MAX; i++) {
		hisi_dpe->clks[i] = devm_clk_get(dev, hisi_dpe_clk_names[i]);
		if (IS_ERR(hisi_dpe->clks[i])) {
			ret = PTR_ERR(hisi_dpe->clks[i]);
			if (ret == -ENOENT) {
				hisi_dpe->clks[i] = NULL;
				continue;
			}
			dev_err(dev, "failed to get clock %s: %d\n",
				hisi_dpe_clk_names[i], ret);
			return ret;
		}
	}

	hisi_dpe->rst = devm_reset_control_get(dev, NULL);
	if (IS_ERR(hisi_dpe->rst)) {
		ret = PTR_ERR(hisi_dpe->rst);
		if (ret == -ENOENT)
			hisi_dpe->rst = NULL;
		else
			return ret;
	}

	return 0;
}

/*
 * Mirrors the Kirin970 DPE power-on order in
 * hisi_dpe.c::hisi_dpe_power_on: clk_set_rate() (see hisi_dpe_power_up) runs
 * first, then the CCF clocks are prepared/enabled, the DSS reset is deasserted,
 * and only then the DPE-internal sub-module clock gates are programmed.
 */
/*
 * Diagnostic dump of the display registers left by the bootloader (UEFI
 * drives this panel successfully before Linux starts). Called after the CCF
 * clocks are enabled but before we overwrite any of these registers.
 */
static void hisi_dpe_dump_boot_state(struct hisi_dpe_device *hisi_dpe)
{
	struct device *dev = &hisi_dpe->pdev->dev;
	void __iomem *d = hisi_dpe->dss_base;
	void __iomem *ldi = d + DSS_LDI0_OFFSET;
	void __iomem *dsi = d + 0x1000;
	void __iomem *mctl = d + DSS_MCTRL_CTL0_OFFSET;
	void __iomem *msys = d + DSS_MCTRL_SYS_OFFSET;
	void __iomem *ovl = d + DSS_OVL0_OFFSET;
	void __iomem *dma = d + DSS_RCH_D0_DMA_OFFSET;
	void __iomem *dfc = d + DSS_RCH_D0_DFC_OFFSET;

	dev_info(dev, "boot LDI: CTRL=%x HRZ=%x/%x/%x VRT=%x/%x/%x PLR=%x WM=%x CMDM=%x FRM=%x CLKEN=%x CLKSEL=%x MODCLK=%x PXL=%x/%x/%x/%x/%x\n",
		 readl(ldi + LDI_CTRL),
		 readl(ldi + LDI_DPI0_HRZ_CTRL0),
		 readl(ldi + LDI_DPI0_HRZ_CTRL1),
		 readl(ldi + LDI_DPI0_HRZ_CTRL2),
		 readl(ldi + LDI_VRT_CTRL0),
		 readl(ldi + LDI_VRT_CTRL1),
		 readl(ldi + LDI_VRT_CTRL2),
		 readl(ldi + LDI_PLR_CTRL),
		 readl(ldi + LDI_WORK_MODE),
		 readl(ldi + LDI_DSI_CMD_MOD_CTRL),
		 readl(ldi + LDI_FRM_MSK),
		 readl(ldi + LDI_CLK_EN),
		 readl(ldi + LDI_CLK_SEL),
		 readl(ldi + LDI_MODULE_CLK_SEL),
		 readl(ldi + LDI_PXL0_DIV2_GT_EN),
		 readl(ldi + LDI_PXL0_DIV4_GT_EN),
		 readl(ldi + LDI_PXL0_GT_EN),
		 readl(ldi + LDI_PXL0_DSI_GT_EN),
		 readl(ldi + LDI_PXL0_DIVXCFG));

	dev_info(dev, "boot DSI: PWR=%x CLKMGR=%x MODE=%x VIDCFG=%x DPI=%x/%x/%x POL=%x PKT=%x TIM=%x/%x/%x V=%x/%x/%x/%x LPCLK=%x PHY=%x/%x/%x/%x TMR=%x/%x/%x MEM=%x\n",
		 readl(dsi + DSI_PWR_UP),
		 readl(dsi + DSI_CLKMGR_CFG),
		 readl(dsi + DSI_MODE_CFG),
		 readl(dsi + DSI_VID_MODE_CFG),
		 readl(dsi + DSI_DPI_COLOR_CODING),
		 readl(dsi + DSI_DPI_VCID),
		 readl(dsi + DSI_PCKHDL_CFG),
		 readl(dsi + DSI_DPI_CFG_POL),
		 readl(dsi + DSI_VID_PKT_SIZE),
		 readl(dsi + DSI_VID_HSA_TIME),
		 readl(dsi + DSI_VID_HBP_TIME),
		 readl(dsi + DSI_VID_HLINE_TIME),
		 readl(dsi + DSI_VID_VSA_LINES),
		 readl(dsi + DSI_VID_VBP_LINES),
		 readl(dsi + DSI_VID_VFP_LINES),
		 readl(dsi + DSI_VID_VACTIVE_LINES),
		 readl(dsi + DSI_LPCLK_CTRL),
		 readl(dsi + DSI_PHY_RSTZ),
		 readl(dsi + DSI_PHY_IF_CFG),
		 readl(dsi + DSI_PHY_ULPS_CTRL),
		 readl(dsi + DSI_PHY_STATUS),
		 readl(dsi + DSI_PHY_TMR_CFG),
		 readl(dsi + DSI_PHY_TMR_LPCLK_CFG),
		 readl(dsi + DSI_PHY_TMR_RD_CFG),
		 readl(dsi + DSI_MEM_CTRL));

	dev_info(dev, "boot MCTL: EN=%x TOP=%x DBG=%x ITF=%x DBUF=%x OV=%x RCH0=%x SEL=%x/%x OEN=%x STARY=%x FL=%x/%x\n",
		 readl(mctl + MCTL_CTL_EN),
		 readl(mctl + MCTL_CTL_TOP),
		 readl(mctl + MCTL_CTL_DBG),
		 readl(mctl + MCTL_CTL_MUTEX_ITF),
		 readl(mctl + MCTL_CTL_MUTEX_DBUF),
		 readl(mctl + MCTL_CTL_MUTEX_OV),
		 readl(mctl + MCTL_CTL_MUTEX_RCH0),
		 readl(msys + MCTL_RCH_OV0_SEL),
		 readl(msys + MCTL_RCH_OV0_SEL1),
		 readl(msys + MCTL_RCH0_OV_OEN),
		 readl(msys + MCTL_RCH0_STARTY),
		 readl(msys + MCTL_RCH0_FLUSH_EN),
		 readl(msys + MCTL_OV0_FLUSH_EN));

	dev_info(dev, "boot DBUF: %x %x %x %x %x %x %x %x %x %x %x %x %x\n",
		 readl(d + DSS_DBUF0_OFFSET + 0x00),
		 readl(d + DSS_DBUF0_OFFSET + 0x04),
		 readl(d + DSS_DBUF0_OFFSET + 0x08),
		 readl(d + DSS_DBUF0_OFFSET + 0x0C),
		 readl(d + DSS_DBUF0_OFFSET + 0x10),
		 readl(d + DSS_DBUF0_OFFSET + 0x14),
		 readl(d + DSS_DBUF0_OFFSET + 0x18),
		 readl(d + DSS_DBUF0_OFFSET + 0x1C),
		 readl(d + DSS_DBUF0_OFFSET + 0x20),
		 readl(d + DSS_DBUF0_OFFSET + 0x24),
		 readl(d + DSS_DBUF0_OFFSET + 0x28),
		 readl(d + DSS_DBUF0_OFFSET + 0x2C),
		 readl(d + DSS_DBUF0_OFFSET + 0x30));

	dev_info(dev, "boot OVL: SIZE=%x BG=%x/%x DST=%x/%x GCFG=%x BLKSZ=%x BLKDBG=%x L0=%x/%x/%x/%x/%x/%x/%x/%x/%x\n",
		 readl(ovl + OV_SIZE),
		 readl(ovl + OV_BG_COLOR_RGB),
		 readl(ovl + OV_BG_COLOR_A),
		 readl(ovl + OV_DST_STARTPOS),
		 readl(ovl + OV_DST_ENDPOS),
		 readl(ovl + OV_GCFG),
		 readl(ovl + OV8_BLOCK_SIZE),
		 readl(ovl + OV8_BLOCK_DBG),
		 readl(ovl + OV_LAYER0_POS),
		 readl(ovl + OV_LAYER0_SIZE),
		 readl(ovl + OV_LAYER0_PATTERN_RGB),
		 readl(ovl + OV_LAYER0_ALPHA_MODE),
		 readl(ovl + OV_LAYER0_ALPHA_A),
		 readl(ovl + OV_LAYER0_CFG),
		 readl(ovl + OV_LAYER0_PSPOS),
		 readl(ovl + OV_LAYER0_PEPOS),
		 readl(ovl + OV_LAYER0_DBG_INFO));

	dev_info(dev, "boot DMA: CH=%x SHADOW=%x CTRL=%x ADDR=%x STRIDE=%x OFT=%x/%x/%x/%x MASK=%x/%x STR=%x/%x\n",
		 readl(dma + CH_CTL),
		 readl(dma + CH_RD_SHADOW),
		 readl(dma + DMA_CTRL),
		 readl(dma + DMA_DATA_ADDR0),
		 readl(dma + DMA_STRIDE0),
		 readl(dma + DMA_OFT_X0),
		 readl(dma + DMA_OFT_Y0),
		 readl(dma + DMA_OFT_X1),
		 readl(dma + DMA_OFT_Y1),
		 readl(dma + DMA_MASK0),
		 readl(dma + DMA_MASK1),
		 readl(dma + DMA_STRETCH_SIZE_VRT),
		 readl(dma + DMA_STRETCH_STRIDE0));

	dev_info(dev, "boot DFC: SIZE=%x PIXIN=%x FMT=%x CLIP=%x/%x/%x ICG=%x DITH=%x PAD=%x BITEXT=%x MIF1=%x AIF=%x\n",
		 readl(dfc + DFC_DISP_SIZE),
		 readl(dfc + DFC_PIX_IN_NUM),
		 readl(dfc + DFC_DISP_FMT),
		 readl(dfc + DFC_CLIP_CTL_HRZ),
		 readl(dfc + DFC_CLIP_CTL_VRZ),
		 readl(dfc + DFC_CTL_CLIP_EN),
		 readl(dfc + DFC_ICG_MODULE),
		 readl(dfc + DFC_DITHER_ENABLE),
		 readl(dfc + DFC_PADDING_CTL),
		 readl(dfc + DFC_BITEXT_CTL),
		 readl(d + DSS_MIF_CH0_OFFSET + MIF_CTRL1),
		 readl(d + DSS_AIF0_CH0_OFFSET + AIF_CH_CTL));

	dev_info(dev, "boot RCH6(D2): DMA=%x/%x/%x/%x/%x OFT=%x/%x/%x/%x DFC=%x/%x/%x/%x/%x MIF1=%x AIF=%x MCTL:OEN=%x STARY=%x FL=%x\n",
		 readl(d + 0x50000 + CH_CTL),
		 readl(d + 0x50000 + CH_RD_SHADOW),
		 readl(d + 0x50000 + DMA_CTRL),
		 readl(d + 0x50000 + DMA_DATA_ADDR0),
		 readl(d + 0x50000 + DMA_STRIDE0),
		 readl(d + 0x50000 + DMA_OFT_X0),
		 readl(d + 0x50000 + DMA_OFT_Y0),
		 readl(d + 0x50000 + DMA_OFT_X1),
		 readl(d + 0x50000 + DMA_OFT_Y1),
		 readl(d + 0x50100 + DFC_DISP_SIZE),
		 readl(d + 0x50100 + DFC_DISP_FMT),
		 readl(d + 0x50100 + DFC_PIX_IN_NUM),
		 readl(d + 0x50100 + DFC_ICG_MODULE),
		 readl(d + 0x50100 + DFC_BITEXT_CTL),
		 readl(d + DSS_MIF_OFFSET + MIF_CTRL_OFFSET * 7 + MIF_CTRL1),
		 readl(d + DSS_VBIF0_AIF + 0x20 * 6 + AIF_CH_CTL),
		 readl(msys + 0x0178),
		 readl(msys + 0x01D8),
		 readl(msys + 0x0118));

	dev_info(dev, "boot SMMU: SCR=%x STAT=%x ERR=%x/%x SMR0-3=%x/%x/%x/%x SMR21=%x\n",
		 readl(d + DSS_SMMU_OFFSET + SMMU_SCR),
		 readl(d + DSS_SMMU_OFFSET + 0x18),
		 readl(d + DSS_SMMU_OFFSET + 0x304),
		 readl(d + DSS_SMMU_OFFSET + 0x308),
		 readl(d + DSS_SMMU_OFFSET + 0x20),
		 readl(d + DSS_SMMU_OFFSET + 0x24),
		 readl(d + DSS_SMMU_OFFSET + 0x28),
		 readl(d + DSS_SMMU_OFFSET + 0x2c),
		 readl(d + DSS_SMMU_OFFSET + 0x20 + 21 * 4));

	dev_info(dev, "boot CLK: GLBMOD=%x GLBMEM=%x MIFEN=%x MIFCLK=%x MIF0=%x LDI_MEM=%x LDI_MODEN=%x LDI_IFBYP=%x MCTL_EN=%x/%x/%x\n",
		 readl(d + GLB_MODULE_CLK_SEL),
		 readl(d + GLB_DSS_MEM_CTRL),
		 readl(d + DSS_MIF_OFFSET + MIF_ENABLE),
		 readl(d + DSS_MIF_OFFSET + MIF_CLK_CTL),
		 readl(d + DSS_MIF_CH6_OFFSET + MIF_CTRL0),
		 readl(ldi + LDI_MEM_CTRL),
		 readl(ldi + LDI_MODULE_CLK_EN),
		 readl(ldi + LDI_IF_BYPASS),
		 readl(mctl + MCTL_CTL_CLK_SEL),
		 readl(mctl + MCTL_CTL_CLK_EN),
		 readl(mctl + MCTL_CTL_FLUSH_STATUS));

	dev_info(dev, "boot DBUF2: FILL0-4=%x/%x/%x/%x/%x LVL=%x/%x DFS=%x THDBEF=%x LP=%x RDSEL=%x MEM=%x CLKSEL=%x CLKEN=%x THDAFT=%x DFSOK=%x FLUX=%x REGDEF=%x RAM=%x\n",
		 readl(d + DSS_DBUF0_OFFSET + 0x28),
		 readl(d + DSS_DBUF0_OFFSET + 0x2C),
		 readl(d + DSS_DBUF0_OFFSET + 0x30),
		 readl(d + DSS_DBUF0_OFFSET + 0x34),
		 readl(d + DSS_DBUF0_OFFSET + 0x38),
		 readl(d + DSS_DBUF0_OFFSET + 0x3C),
		 readl(d + DSS_DBUF0_OFFSET + 0x40),
		 readl(d + DSS_DBUF0_OFFSET + 0x44),
		 readl(d + DSS_DBUF0_OFFSET + 0x48),
		 readl(d + DSS_DBUF0_OFFSET + 0x4C),
		 readl(d + DSS_DBUF0_OFFSET + 0x50),
		 readl(d + DSS_DBUF0_OFFSET + 0x54),
		 readl(d + DSS_DBUF0_OFFSET + 0x5C),
		 readl(d + DSS_DBUF0_OFFSET + 0x60),
		 readl(d + DSS_DBUF0_OFFSET + 0x64),
		 readl(d + DSS_DBUF0_OFFSET + 0x68),
		 readl(d + DSS_DBUF0_OFFSET + 0x6C),
		 readl(d + DSS_DBUF0_OFFSET + 0xA4),
		 readl(d + DSS_DBUF0_OFFSET + 0xA8));

	dev_info(dev, "boot MIF6/AIF6 extra: MIF2-5=%x/%x/%x/%x MIFHS=%x MIFLS=%x AIFHS=%x AIFLS=%x\n",
		 readl(d + DSS_MIF_CH6_OFFSET + MIF_CTRL2),
		 readl(d + DSS_MIF_CH6_OFFSET + MIF_CTRL3),
		 readl(d + DSS_MIF_CH6_OFFSET + MIF_CTRL4),
		 readl(d + DSS_MIF_CH6_OFFSET + MIF_CTRL5),
		 readl(d + DSS_MIF_OFFSET + 0x500),
		 readl(d + DSS_MIF_OFFSET + 0x504),
		 readl(d + DSS_AIF0_CH6_OFFSET + 0x0004),
		 readl(d + DSS_AIF0_CH6_OFFSET + 0x0008));

	dev_info(dev, "boot DPP extra: IMGINFO=%x ACMMEM=%x GAMAMEM=%x DEGMEM=%x GPMMEM=%x HGAMMA=%x HLOCAL=%x HFNA=%x DBG1/2=%x/%x\n",
		 readl(d + DSS_HI_ACE_OFFSET + DPE_IMAGE_INFO),
		 readl(d + DSS_DPP_ACM_OFFSET + ACM_MEM_CTRL_ES),
		 readl(d + DSS_DPP_GAMA_OFFSET + GAMA_MEM_CTRL),
		 readl(d + DSS_DPP_DEGAMMA_OFFSET + DEGAMA_MEM_CTRL),
		 readl(d + DSS_DPP_GMP_OFFSET + GMP_MEM_CTRL),
		 readl(d + DSS_HI_ACE_OFFSET + 0x000C),
		 readl(d + DSS_HI_ACE_OFFSET + 0x0010),
		 readl(d + DSS_HI_ACE_OFFSET + 0x0014),
		 readl(d + DSS_DPP_OFFSET + 0x30),
		 readl(d + DSS_DPP_OFFSET + 0x34));

	dev_info(dev, "boot MCTL2: RCH6MUTEX=%x MOD6DBG=%x FLUSHST=%x DPP_DBG=%x/%x RAMCLK=%x\n",
		 readl(mctl + MCTL_CTL_MUTEX_RCH6),
		 readl(msys + 0x218),
		 readl(mctl + MCTL_CTL_FLUSH_STATUS),
		 readl(d + DSS_DPP_OFFSET + DPP_DBG1_CNT),
		 readl(d + DSS_DPP_OFFSET + DPP_DBG2_CNT),
		 readl(d + DSS_HI_ACE_OFFSET + DPE_RAMCLK_FUNC));

	dev_info(dev, "boot DPP: SZ=%x/%x CLKSEL=%x CLKEN=%x CSC=%x/%x GAMA=%x/%x DEGAMA=%x/%x XCC=%x GMP=%x/%x ACM=%x ARSR=%x ACE=%x NR=%x\n",
		 readl(d + DSS_DPP_OFFSET + DPP_IMG_SIZE_BEF_SR),
		 readl(d + DSS_DPP_OFFSET + DPP_IMG_SIZE_AFT_SR),
		 readl(d + DSS_DPP_OFFSET + DPP_CLK_SEL),
		 readl(d + DSS_DPP_OFFSET + DPP_CLK_EN),
		 readl(d + DSS_DPP_CSC_RGB2YUV10B_OFFSET + CSC10B_MODULE_EN),
		 readl(d + DSS_DPP_CSC_YUV2RGB10B_OFFSET + CSC10B_MODULE_EN),
		 readl(d + DSS_DPP_GAMA_OFFSET + GAMA_EN),
		 readl(d + DSS_DPP_GAMA_OFFSET + GAMA_MEM_CTRL),
		 readl(d + DSS_DPP_DEGAMMA_OFFSET + DEGAMA_EN),
		 readl(d + DSS_DPP_DEGAMMA_OFFSET + DEGAMA_MEM_CTRL),
		 readl(d + DSS_DPP_XCC_OFFSET + XCC_EN),
		 readl(d + DSS_DPP_GMP_OFFSET + GMP_EN),
		 readl(d + DSS_DPP_GMP_OFFSET + GMP_MEM_CTRL),
		 readl(d + DSS_DPP_ACM_OFFSET + ACM_EN),
		 readl(d + DSS_POST_SCF_OFFSET + ARSR_POST_MODE),
		 readl(d + DSS_HI_ACE_OFFSET + DPE_BYPASS_ACE),
		 readl(d + DSS_HI_ACE_OFFSET + DPE_BYPASS_NR));
}

void hisi_dpe_dump_extended(struct hisi_dpe_device *hisi_dpe, const char *tag)
{
	struct device *dev = &hisi_dpe->pdev->dev;
	void __iomem *d = hisi_dpe->dss_base;
	void __iomem *m = d + DSS_MCTRL_CTL0_OFFSET;
	void __iomem *s = d + DSS_MCTRL_SYS_OFFSET;
	void __iomem *o = d + DSS_OVL0_OFFSET;
	void __iomem *dma = d + DSS_RCH_D2_DMA_OFFSET;
	void __iomem *dfc = d + DSS_RCH_D2_DFC_OFFSET;
	void __iomem *dpp = d + DSS_DPP_OFFSET;
	void __iomem *smmu = d + DSS_SMMU_OFFSET;
	void __iomem *ldi = d + DSS_LDI0_OFFSET;

	dev_info(dev, "%s MCTLX: MUTEX=%x MUTEXST=%x CLEAR=%x CACK=%x MTOUT=%x STATUS=%x INTEN=%x SWST=%x STSEL=%x ENDSEL=%x CLKSEL=%x CLKEN=%x\n",
		 tag, readl(m + MCTL_CTL_MUTEX), readl(m + MCTL_CTL_MUTEX_STATUS),
		 readl(m + MCTL_CTL_CLEAR), readl(m + MCTL_CTL_CACK_TOUT),
		 readl(m + MCTL_CTL_MUTEX_TOUT), readl(m + MCTL_CTL_STATUS),
		 readl(m + MCTL_CTL_INTEN), readl(m + MCTL_CTL_SW_ST),
		 readl(m + MCTL_CTL_ST_SEL), readl(m + MCTL_CTL_END_SEL),
		 readl(m + MCTL_CTL_CLK_SEL), readl(m + MCTL_CTL_CLK_EN));
	dev_info(dev, "%s MCTLS: MCTLCLKEN=%x MODCLKEN=%x M15ST=%x M16ST=%x M17DBG=%x M17ST=%x M19ST=%x M20ST=%x MOD6DBG=%x\n",
		 tag, readl(s + MCTL_MCTL_CLK_EN), readl(s + MCTL_MOD_CLK_EN),
		 readl(s + MCTL_MOD14_STATUS + 4), readl(s + MCTL_MOD16_STATUS),
		 readl(s + MCTL_MOD17_DBG), readl(s + MCTL_MOD17_STATUS),
		 readl(s + MCTL_MOD19_STATUS), readl(s + MCTL_MOD20_STATUS),
		 readl(s + 0x218));
	dev_info(dev, "%s OVLX: CLKSEL=%x CLKEN=%x BASEDBG=%x RDSEL=%x REGDEF=%x L1-7CFG=%x/%x/%x/%x/%x/%x/%x\n",
		 tag, readl(o + OV8_CLK_SEL), readl(o + OV8_CLK_EN),
		 readl(o + OV8_BASE_DBG_INFO), readl(o + OV8_RD_SHADOW_SEL),
		 readl(o + OV8_REG_DEFAULT),
		 readl(o + OV_LAYER0_CFG + 0x60), readl(o + OV_LAYER0_CFG + 0xC0),
		 readl(o + OV_LAYER0_CFG + 0x120), readl(o + OV_LAYER0_CFG + 0x180),
		 readl(o + OV_LAYER0_CFG + 0x1E0), readl(o + OV_LAYER0_CFG + 0x240),
		 readl(o + OV_LAYER0_CFG + 0x2A0));
	dev_info(dev, "%s DMAx: CHCLKSEL=%x CHCLKEN=%x SECU=%x SWEND=%x STRETCH=%x MASK=%x/%x DNUM=%x VPP=%x BUFCTRL=%x\n",
		 tag, readl(dma + CH_CLK_SEL), readl(dma + CH_CLK_EN),
		 readl(dma + CH_SECU_EN), readl(dma + CH_SW_END_REQ),
		 readl(dma + DMA_STRETCH_SIZE_VRT), readl(dma + DMA_MASK0),
		 readl(dma + DMA_MASK1), readl(dma + DMA_DATA_NUM0),
		 readl(dma + VPP_CTRL), readl(dma + DMA_BUF_CTRL));
	dev_info(dev, "%s DFCx: SIZE=%x FMT=%x PIXIN=%x CLIP=%x/%x/%x ICG=%x DITH=%x PAD=%x BITEXT=%x\n",
		 tag, readl(dfc + DFC_DISP_SIZE), readl(dfc + DFC_DISP_FMT),
		 readl(dfc + DFC_PIX_IN_NUM), readl(dfc + DFC_CLIP_CTL_HRZ),
		 readl(dfc + DFC_CLIP_CTL_VRZ), readl(dfc + DFC_CTL_CLIP_EN),
		 readl(dfc + DFC_ICG_MODULE), readl(dfc + DFC_DITHER_ENABLE),
		 readl(dfc + DFC_PADDING_CTL), readl(dfc + DFC_BITEXT_CTL));
	dev_info(dev, "%s DPPx: RDSEL=%x DEF=%x CLKSEL=%x CLKEN=%x CNT=%x/%x DBG=%x/%x/%x/%x INTS=%x MSK=%x\n",
		 tag, readl(dpp + DPP_RD_SHADOW_SEL), readl(dpp + DPP_DEFAULT),
		 readl(dpp + DPP_CLK_SEL), readl(dpp + DPP_CLK_EN),
		 readl(dpp + DPP_DBG1_CNT), readl(dpp + DPP_DBG2_CNT),
		 readl(dpp + DPP_DBG1), readl(dpp + DPP_DBG2),
		 readl(dpp + DPP_DBG3), readl(dpp + DPP_DBG4),
		 readl(dpp + DPP_INTS), readl(dpp + DPP_INT_MSK));
	dev_info(dev, "%s SMMUx: INTRAW=%x INTSTAT=%x ERR=%x/%x SCR=%x SMR21=%x\n",
		 tag, readl(smmu + SMMU_INTRAW_NS), readl(smmu + SMMU_INTSTAT_NS),
		 readl(smmu + SMMU_ERR_RDADDR), readl(smmu + SMMU_ERR_WRADDR),
		 readl(smmu + SMMU_SCR), readl(smmu + SMMU_SMRx_NS + 21 * 4));
	dev_info(dev, "%s LDIx: VINACT=%x CMDEVT=%x VESA=%x ITFMSK=%x ITFINTS=%x GLBINTS=%x GLBMSK=%x\n",
		 tag, readl(ldi + LDI_VINACT_MSK_LEN), readl(ldi + LDI_CMD_EVENT_SEL),
		 readl(ldi + LDI_VESA_CLK_SEL), readl(ldi + LDI_CPU_ITF_INT_MSK),
		 readl(ldi + LDI_CPU_ITF_INTS), readl(d + GLB_CPU_PDP_INTS),
		 readl(d + GLB_CPU_PDP_INT_MSK));
}

int hisi_dpe_clk_enable(struct hisi_dpe_device *hisi_dpe)
{
	struct device *dev = &hisi_dpe->pdev->dev;
	int i, ret;

	for (i = 0; i < HISI_DPE_CLK_MAX; i++) {
		if (!hisi_dpe->clks[i])
			continue;

		ret = clk_prepare_enable(hisi_dpe->clks[i]);
		if (ret) {
			dev_err(dev, "failed to enable clock %s: %d\n",
				hisi_dpe_clk_names[i], ret);
			goto err_disable_clks;
		}
	}

	if (hisi_dpe->rst) {
		ret = reset_control_deassert(hisi_dpe->rst);
		if (ret) {
			dev_err(dev, "failed to deassert reset: %d\n", ret);
			goto err_disable_clks;
		}
	}

	hisi_dpe_dump_boot_state(hisi_dpe);

	/*
	 * Snapshot the bootloader's channel defaults (vendor rdma/aif/mif init
	 * does the same at probe) before inner_clk_enable() or any plane write
	 * can change them.
	 */
	if (!hisi_dpe->ch_defaults.valid) {
		void __iomem *d = hisi_dpe->dss_base;
		void __iomem *dma = d + DSS_RCH_D2_DMA_OFFSET;
		void __iomem *aif = d + DSS_AIF0_CH6_OFFSET;
		void __iomem *mif = d + DSS_MIF_CH6_OFFSET;

		hisi_dpe->ch_defaults.valid = true;
		hisi_dpe->ch_defaults.dma_ch_ctl = readl(dma + CH_CTL);
		hisi_dpe->ch_defaults.dma_ch_rd_shadow = readl(dma + CH_RD_SHADOW);
		hisi_dpe->ch_defaults.dma_buf_ctrl = readl(dma + DMA_BUF_CTRL);
		hisi_dpe->ch_defaults.dma_stretch_vrt = readl(dma + DMA_STRETCH_SIZE_VRT);
		hisi_dpe->ch_defaults.aif_ch_ctl = readl(aif + AIF_CH_CTL);
		hisi_dpe->ch_defaults.aif_ch_hs = readl(aif + AIF_CH_HS);
		hisi_dpe->ch_defaults.aif_ch_ls = readl(aif + AIF_CH_LS);
		hisi_dpe->ch_defaults.mif_ctrl1 = readl(mif + MIF_CTRL1);
		hisi_dpe->ch_defaults.dfc_bitext = readl(d + DSS_RCH_D2_DFC_OFFSET + DFC_BITEXT_CTL);
		hisi_dpe->ch_defaults.ovl_blkdbg = readl(d + DSS_OVL0_OFFSET + OV8_BLOCK_DBG);
		hisi_dpe->ch_defaults.ovl_bg_a = readl(d + DSS_OVL0_OFFSET + OV_BG_COLOR_A);
		hisi_dpe->ch_defaults.ovl_alpha_a = readl(d + DSS_OVL0_OFFSET + OV_LAYER0_ALPHA_A);
		hisi_dpe->ch_defaults.ovl_pepos = readl(d + DSS_OVL0_OFFSET + OV_LAYER0_PEPOS);
		dev_info(&hisi_dpe->pdev->dev,
			 "boot ch6 defaults: CH_CTL=%x SHADOW=%x BUFCTRL=%x STRETCH=%x AIF=%x/%x/%x MIF1=%x DFC=%x BLKDBG=%x BGA=%x L0A=%x PEPOS=%x\n",
			 hisi_dpe->ch_defaults.dma_ch_ctl,
			 hisi_dpe->ch_defaults.dma_ch_rd_shadow,
			 hisi_dpe->ch_defaults.dma_buf_ctrl,
			 hisi_dpe->ch_defaults.dma_stretch_vrt,
			 hisi_dpe->ch_defaults.aif_ch_ctl,
			 hisi_dpe->ch_defaults.aif_ch_hs,
			 hisi_dpe->ch_defaults.aif_ch_ls,
			 hisi_dpe->ch_defaults.mif_ctrl1,
			 hisi_dpe->ch_defaults.dfc_bitext,
			 hisi_dpe->ch_defaults.ovl_blkdbg,
			 hisi_dpe->ch_defaults.ovl_bg_a,
			 hisi_dpe->ch_defaults.ovl_alpha_a,
			 hisi_dpe->ch_defaults.ovl_pepos);
	}

	hisi_dpe_dump_extended(hisi_dpe, "boot");

	hisi_dpe_inner_clk_enable(hisi_dpe->dss_base);

	return 0;

err_disable_clks:
	for (i--; i >= 0; i--) {
		if (hisi_dpe->clks[i])
			clk_disable_unprepare(hisi_dpe->clks[i]);
	}
	return ret;
}

void hisi_dpe_clk_disable(struct hisi_dpe_device *hisi_dpe)
{
	int i;

	if (hisi_dpe->rst)
		reset_control_assert(hisi_dpe->rst);

	for (i = HISI_DPE_CLK_MAX - 1; i >= 0; i--) {
		if (hisi_dpe->clks[i])
			clk_disable_unprepare(hisi_dpe->clks[i]);
	}
}

/*
 * Pixel (DPI0/LDI0) clock for the COR-AL00 panel. Android sets dss_pxl0_clk to
 * panel_info.pxl_clk_rate directly (see dpe_set_clk_rate in
 * hisi_dpe_utils_kirin970.c), not derived as a divider of the DPE core clock.
 *
 * hw,lcdkit-panel-pxl-clk = <192> in cor_vn2_boe_ft8719_6p3_1080p_video.dtsi is
 * in MHz (lcdkit_panel_adaptor_hs.c multiplies it by 1000000), and it matches
 * the mode's drm_display_mode.clock = 192000 kHz:
 *
 *   htotal 1272 * vtotal 2515 * 60 fps = 191944 kHz  ->  rounded to 192 MHz
 *
 * The earlier 151.2 MHz figure was a 1272*2515*47.5fps arithmetic slip; the
 * panel is a 60 Hz panel (hw,lcdkit-panel-fps / the fps_func_switch default),
 * so 192 MHz is the rate the LDI actually has to run at.
 */
#define HISI_DPE_PXL0_CLK_RATE	192000000

int hisi_dpe_clk_set_rate(struct hisi_dpe_device *hisi_dpe,
			  unsigned long rate)
{
	struct device *dev = &hisi_dpe->pdev->dev;
	int ret;

	/*
	 * PRI (DSS core) clock.  Android's get_dss_vote_cmd() picks
	 * DEFAULT_DSS_CORE_CLK_RATE_L1 (300 MHz) for a 1080p primary panel
	 * on Kirin970 (RES_1080P branch, core_clk_upt_support = 1).
	 * 554 MHz is DEFAULT_DSS_CORE_CLK_RATE_L3 which only applies to
	 * 4K or >110 Hz panels; running at L3 without the matching
	 * 0.80V regulator vote can be unstable.
	 */
	if (hisi_dpe->clks[HISI_DPE_CLK_PRI]) {
		ret = clk_set_rate(hisi_dpe->clks[HISI_DPE_CLK_PRI], rate);
		if (ret) {
			dev_err(dev, "failed to set pri clk rate: %d\n", ret);
			return ret;
		}
	}

	/*
	 * MMBUF clock.  Android's dpe_set_clk_rate() always sets this for
	 * Kirin970; the 1080p vote is DEFAULT_DSS_MMBUF_CLK_RATE_L1 =
	 * 238 MHz.  Without it the clock sits at its boot default and the
	 * memory-buffer bandwidth calculation (init_dbuf) is wrong.
	 */
	if (hisi_dpe->clks[HISI_DPE_CLK_MMBUF]) {
		ret = clk_set_rate(hisi_dpe->clks[HISI_DPE_CLK_MMBUF],
				   238000000);
		if (ret)
			dev_err(dev, "failed to set mmbuf clk rate: %d\n",
				ret);
	}

	if (hisi_dpe->clks[HISI_DPE_CLK_PXL0]) {
		ret = clk_set_rate(hisi_dpe->clks[HISI_DPE_CLK_PXL0],
				   HISI_DPE_PXL0_CLK_RATE);
		if (ret) {
			dev_err(dev, "failed to set pxl0 clk rate: %d\n", ret);
			return ret;
		}
	}

	return 0;
}
