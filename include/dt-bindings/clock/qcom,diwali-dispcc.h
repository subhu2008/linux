/* SPDX-License-Identifier: (GPL-2.0-only OR BSD-2-Clause) */
/*
 * Copyright (c) 2026. All rights reserved.
 */

#ifndef _DT_BINDINGS_CLK_QCOM_DISP_CC_DIWALI_H
#define _DT_BINDINGS_CLK_QCOM_DISP_CC_DIWALI_H

/* DISP_CC clocks */
#define DISP_CC_MDSS_AHB_CLK					0
#define DISP_CC_MDSS_AHB_CLK_SRC				1
#define DISP_CC_MDSS_BYTE0_CLK					2
#define DISP_CC_MDSS_BYTE0_CLK_SRC				3
#define DISP_CC_MDSS_BYTE0_DIV_CLK_SRC				4
#define DISP_CC_MDSS_BYTE0_INTF_CLK				5
#define DISP_CC_MDSS_ESC0_CLK					6
#define DISP_CC_MDSS_ESC0_CLK_SRC				7
#define DISP_CC_MDSS_MDP_CLK					8
#define DISP_CC_MDSS_MDP_CLK_SRC				9
#define DISP_CC_MDSS_MDP_LUT_CLK				10
#define DISP_CC_MDSS_PCLK0_CLK					11
#define DISP_CC_MDSS_PCLK0_CLK_SRC				12
#define DISP_CC_MDSS_VSYNC_CLK					13
#define DISP_CC_MDSS_VSYNC_CLK_SRC				14

#define DISP_CC_PLL0						15
#define DISP_CC_PLL1						16

/* DISP_CC GDSCR */
#define MDSS_GDSC						0
#define MDSS_INT2_GDSC						1

/* DISP_CC resets */
#define DISP_CC_MDSS_CORE_BCR					0

#endif
