// SPDX-License-Identifier: GPL-2.0-only
/*
 * Chipone ICNA35XX Driver IC panels driver
 *
 * Copyright (c) 2025 Teguh Sobirin <teguh@sobir.in>
 */

#include <linux/backlight.h>
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_graph.h>
#include <linux/regulator/consumer.h>
#include <linux/string.h>

#include <video/mipi_display.h>

#include <drm/display/drm_dsc.h>
#include <drm/display/drm_dsc_helper.h>
#include <drm/drm_connector.h>
#include <drm/drm_crtc.h>
#include <drm/drm_mipi_dsi.h>
#include <drm/drm_modes.h>
#include <drm/drm_of.h>
#include <drm/drm_panel.h>
#include <drm/drm_probe_helper.h>

struct panel_info {
	struct drm_panel panel;
	struct drm_connector *connector;
	struct mipi_dsi_device *dsi;
	struct panel_desc *desc;
	enum drm_panel_orientation orientation;

	struct gpio_desc *reset_gpio;
	struct regulator_bulk_data *supplies;
};

enum panel_init_type {
	PANEL_INIT_GENERIC,
	PANEL_INIT_DCS_SHORT,
	PANEL_INIT_DCS_SHORT_PARAM,
};

struct panel_init_cmd {
	enum panel_init_type type;
	unsigned int delay_ms;
	unsigned int len;
	u8 data[41];
};

struct panel_desc {
	unsigned int width_mm;
	unsigned int height_mm;

	unsigned int bpc;
	unsigned int lanes;
	unsigned long mode_flags;
	enum mipi_dsi_pixel_format format;

	const struct drm_display_mode *modes;
	unsigned int num_modes;
	int (*init_sequence)(struct panel_info *pinfo);
	void (*reset)(struct panel_info *pinfo);

	const struct regulator_bulk_data *supplies;
	unsigned int num_supplies;

	unsigned int brightness_max;
	unsigned int power_on_delay_ms;
	unsigned int power_off_delay_ms;

	u8 frame_rate_cmd;

	struct drm_dsc_config dsc;
};

static const struct regulator_bulk_data panel_supplies[] = {
	{ .supply = "vdd" },
	{ .supply = "vddio" },
	{ .supply = "vci" },
	{ .supply = "disp" },
	{ .supply = "blvdd" },
};

static const struct regulator_bulk_data m55xq_supplies[] = {
	{ .supply = "vddio" },
	{ .supply = "dvdd" },
	{ .supply = "vci" },
};

static inline struct panel_info *to_panel_info(struct drm_panel *panel)
{
	return container_of(panel, struct panel_info, panel);
}

static int icna3512_init_sequence(struct panel_info *pinfo)
{
	struct mipi_dsi_multi_context dsi_ctx = { .dsi = pinfo->dsi };
	struct drm_dsc_picture_parameter_set pps;

	pinfo->dsi->mode_flags |= MIPI_DSI_MODE_LPM;

	mipi_dsi_generic_write_seq_multi(&dsi_ctx, 0x9C, 0xA5, 0xA5);
	mipi_dsi_generic_write_seq_multi(&dsi_ctx, 0xFD, 0x5A, 0x5A);

	mipi_dsi_generic_write_seq_multi(&dsi_ctx, 0x53, 0xE0);
	mipi_dsi_generic_write_seq_multi(&dsi_ctx, 0x35, 0x00);

	mipi_dsi_dcs_exit_sleep_mode_multi(&dsi_ctx);

	mipi_dsi_msleep(&dsi_ctx, 120);

	mipi_dsi_generic_write_seq_multi(&dsi_ctx, 0x9F, 0x0F);
	mipi_dsi_generic_write_seq_multi(&dsi_ctx, 0xCE, 0x22);

	mipi_dsi_generic_write_seq_multi(&dsi_ctx, 0x9F, 0x01);

	/* 165 hz */
	mipi_dsi_generic_write_seq_multi(&dsi_ctx, 0x48, 0x20);

	drm_dsc_pps_payload_pack(&pps, &pinfo->desc->dsc);
	mipi_dsi_picture_parameter_set_multi(&dsi_ctx, &pps);

	mipi_dsi_msleep(&dsi_ctx, 20);

	mipi_dsi_dcs_set_display_on_multi(&dsi_ctx);

	return dsi_ctx.accum_err;
}

static int icna3520_init_sequence(struct panel_info *pinfo)
{
	struct mipi_dsi_multi_context dsi_ctx = { .dsi = pinfo->dsi };
	struct drm_dsc_picture_parameter_set pps;

	pinfo->dsi->mode_flags |= MIPI_DSI_MODE_LPM;

	mipi_dsi_generic_write_seq_multi(&dsi_ctx, 0x9C, 0xA5, 0xA5);
	mipi_dsi_generic_write_seq_multi(&dsi_ctx, 0xFD, 0x5A, 0x5A);

	mipi_dsi_generic_write_seq_multi(&dsi_ctx, 0x53, 0xE0);
	mipi_dsi_generic_write_seq_multi(&dsi_ctx, 0x35, 0x00);

	mipi_dsi_dcs_exit_sleep_mode_multi(&dsi_ctx);

	mipi_dsi_msleep(&dsi_ctx, 120);

	/* 120 hz */
	mipi_dsi_generic_write_seq_multi(&dsi_ctx, 0x48, 0x00);
	mipi_dsi_generic_write_seq_multi(&dsi_ctx, 0x9F, 0x00);
	mipi_dsi_generic_write_seq_multi(&dsi_ctx, 0xB3,
		0x00, 0xD8, 0x00, 0x1C, 0x00, 0x4C);

	mipi_dsi_generic_write_seq_multi(&dsi_ctx, 0x9F, 0x01);
	mipi_dsi_generic_write_seq_multi(&dsi_ctx, 0xB2, 0x00);

	mipi_dsi_generic_write_seq_multi(&dsi_ctx, 0x9F, 0x0D);
	mipi_dsi_generic_write_seq_multi(&dsi_ctx, 0xB2, 0x27);
	mipi_dsi_generic_write_seq_multi(&dsi_ctx, 0xB6, 0x03);
	mipi_dsi_generic_write_seq_multi(&dsi_ctx, 0xBB, 0x01);
	mipi_dsi_generic_write_seq_multi(&dsi_ctx, 0xB2, 0x24);

	drm_dsc_pps_payload_pack(&pps, &pinfo->desc->dsc);
	mipi_dsi_picture_parameter_set_multi(&dsi_ctx, &pps);

	mipi_dsi_msleep(&dsi_ctx, 20);

	mipi_dsi_dcs_set_display_on_multi(&dsi_ctx);

	return dsi_ctx.accum_err;
}


/*
 * ICNA3512 Tianma OLED (Samsung M55XQ).
 *
 * This is the stock DSI on-command stream, preserved packet-for-packet.
 * The downstream driver sends the DSC picture parameter set through the
 * vendor 0xc7/0xc8/0xc9 registers, so do the same here instead of using
 * the standard DSI PPS message.
 */
static const struct panel_init_cmd m55xq_init_cmds[] = {
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 3, .data = { 0x9c, 0xa5, 0xa5 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 3, .data = { 0xfd, 0x5a, 0x5a } },
	{ .type = PANEL_INIT_DCS_SHORT_PARAM, .delay_ms = 0, .len = 2, .data = { 0x48, 0x00 } },
	{ .type = PANEL_INIT_DCS_SHORT_PARAM, .delay_ms = 0, .len = 2, .data = { 0x53, 0xe8 } },
	{ .type = PANEL_INIT_DCS_SHORT, .delay_ms = 0, .len = 1, .data = { 0x35 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 2, .data = { 0x9f, 0x02 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 32, .data = { 0xb2, 0x00, 0xc1, 0x32, 0x32, 0x10, 0x10, 0x11, 0x12, 0x12, 0x12, 0x12, 0x12, 0x12, 0x20, 0x20, 0x78, 0x10, 0x10, 0x10, 0x10, 0x33, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x11, 0x25 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 14, .data = { 0xb4, 0x00, 0x01, 0x09, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 13, .data = { 0xb5, 0x31, 0x01, 0x31, 0x31, 0x31, 0x31, 0x2a, 0x31, 0x31, 0x31, 0x31, 0x2a } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 29, .data = { 0xb6, 0x58, 0xe7, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 17, .data = { 0xb7, 0x00, 0x40, 0x15, 0x10, 0x10, 0x15, 0x00, 0x06, 0x06, 0x05, 0x06, 0x06, 0x05, 0x06, 0x06, 0x05 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 14, .data = { 0xb8, 0x00, 0x00, 0x00, 0x94, 0x2e, 0x94, 0x2e, 0x94, 0x2e, 0x94, 0x2e, 0x94, 0x2e } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 7, .data = { 0xb9, 0x01, 0x2d, 0x2d, 0x2d, 0x2d, 0x2d } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 9, .data = { 0xba, 0x00, 0xff, 0x35, 0x03, 0x35, 0x03, 0x11, 0x01 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 21, .data = { 0xbb, 0x91, 0x4b, 0x78, 0x69, 0x91, 0x4b, 0x78, 0x69, 0x91, 0x4b, 0x78, 0x69, 0x91, 0x4b, 0x78, 0x69, 0x6e, 0x4b, 0x78, 0x46 } },
	{ .type = PANEL_INIT_DCS_SHORT_PARAM, .delay_ms = 0, .len = 2, .data = { 0xbd, 0x03 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 17, .data = { 0xbe, 0x0c, 0x00, 0x10, 0x10, 0x00, 0x03, 0x01, 0x09, 0xa0, 0x01, 0x2a, 0x00, 0x1a, 0x20, 0x00, 0x00 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 15, .data = { 0xbf, 0x00, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 17, .data = { 0xc0, 0x07, 0x00, 0x2a, 0x00, 0x2b, 0x00, 0x28, 0x00, 0x29, 0x00, 0x01, 0x00, 0x3d, 0x3d, 0x3d, 0x3d } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 17, .data = { 0xc1, 0x07, 0x00, 0x2a, 0x00, 0x2b, 0x00, 0x28, 0x00, 0x29, 0x00, 0x01, 0x00, 0x3d, 0x3d, 0x3d, 0x3d } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 13, .data = { 0xc2, 0x13, 0xc0, 0x00, 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 16, .data = { 0xc3, 0x00, 0x00, 0x06, 0x06, 0x00, 0x04, 0x04, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x02 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 16, .data = { 0xc4, 0x00, 0x01, 0x01, 0x01, 0x01, 0x00, 0x08, 0x0b, 0x00, 0x0b, 0x0b, 0x00, 0x00, 0x00, 0x00 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 27, .data = { 0xc6, 0x00, 0x00, 0x02, 0x00, 0x11, 0x00, 0x00, 0x00, 0x00, 0x00, 0x50, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x11, 0x00, 0x00, 0x00, 0x00, 0x00, 0x55, 0x10, 0x00 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 27, .data = { 0xc7, 0x44, 0x00, 0xff, 0x00, 0xff, 0x44, 0x00, 0xff, 0x00, 0xff, 0x04, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 27, .data = { 0xc8, 0xcc, 0x00, 0xff, 0x00, 0xff, 0xcc, 0x00, 0xff, 0x00, 0xff, 0x0c, 0x00, 0xff, 0xcc, 0x00, 0xff, 0x00, 0xff, 0xcc, 0x00, 0xff, 0x00, 0xff, 0x0c, 0x00, 0xff } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 27, .data = { 0xcd, 0x00, 0x35, 0xc0, 0x35, 0xc0, 0x00, 0x35, 0xc0, 0x35, 0xc0, 0x00, 0x35, 0xc0, 0x00, 0x00, 0x4d, 0x00, 0x4d, 0x00, 0x00, 0x4d, 0x00, 0x4d, 0x00, 0x00, 0x4d } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 17, .data = { 0xd3, 0x00, 0x00, 0x02, 0x00, 0x00, 0x03, 0x00, 0x00, 0x03, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 14, .data = { 0xd5, 0x00, 0x00, 0x2d, 0x00, 0x2d, 0x00, 0x00, 0x2d, 0x00, 0x2d, 0x00, 0x00, 0x2d } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 9, .data = { 0xd6, 0x10, 0x00, 0x10, 0x1f, 0x00, 0x10, 0x20, 0x00 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 8, .data = { 0xd7, 0x0a, 0xaa, 0xaa, 0xa1, 0x34, 0x34, 0x11 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 17, .data = { 0xd8, 0x9f, 0x00, 0x40, 0x9f, 0x00, 0x40, 0x9f, 0x00, 0x40, 0x9f, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00 } },
	{ .type = PANEL_INIT_DCS_SHORT_PARAM, .delay_ms = 0, .len = 2, .data = { 0xd9, 0x01 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 7, .data = { 0xdd, 0x01, 0x05, 0x05, 0x05, 0x05, 0x05 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 7, .data = { 0xde, 0x00, 0x0d, 0x0d, 0x0d, 0x0d, 0x01 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 23, .data = { 0xdf, 0x00, 0x00, 0x10, 0x10, 0x08, 0xcc, 0x00, 0xff, 0x00, 0xff, 0xcc, 0x00, 0xff, 0x00, 0xff, 0x0c, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 5, .data = { 0xe8, 0x00, 0x00, 0x00, 0x00 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 13, .data = { 0xe9, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0f, 0x0f, 0x00, 0x00, 0x00, 0x19, 0x0a } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 7, .data = { 0xea, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 11, .data = { 0xee, 0x1f, 0x00, 0x00, 0xbb, 0x0c, 0x22, 0x50, 0x88, 0x88, 0x29 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 6, .data = { 0xef, 0x00, 0x80, 0x87, 0x80, 0x93 } },
	{ .type = PANEL_INIT_DCS_SHORT_PARAM, .delay_ms = 0, .len = 2, .data = { 0x9f, 0x0f } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 11, .data = { 0xb3, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x20, 0x00, 0x00 } },
	{ .type = PANEL_INIT_DCS_SHORT, .delay_ms = 120, .len = 1, .data = { 0x11 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 3, .data = { 0x51, 0x00, 0x00 } },
	{ .type = PANEL_INIT_DCS_SHORT_PARAM, .delay_ms = 0, .len = 2, .data = { 0x9f, 0x01 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 5, .data = { 0xd9, 0x00, 0x00, 0x80, 0xd0 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 3, .data = { 0xc6, 0x11, 0x8a } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 33, .data = { 0xc7, 0x11, 0x00, 0x00, 0x89, 0x30, 0x80, 0x09, 0x60, 0x04, 0x38, 0x00, 0x14, 0x02, 0x1c, 0x02, 0x1c, 0x02, 0x00, 0x02, 0x0e, 0x00, 0x20, 0x01, 0xe8, 0x00, 0x07, 0x00, 0x0c, 0x05, 0x0e, 0x05, 0x16 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 33, .data = { 0xc8, 0x18, 0x00, 0x10, 0xf0, 0x03, 0x0c, 0x20, 0x00, 0x06, 0x0b, 0x0b, 0x33, 0x0e, 0x1c, 0x2a, 0x38, 0x46, 0x54, 0x62, 0x69, 0x70, 0x77, 0x79, 0x7b, 0x7d, 0x7e, 0x01, 0x02, 0x01, 0x00, 0x09, 0x40 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 25, .data = { 0xc9, 0x09, 0xbe, 0x19, 0xfc, 0x19, 0xfa, 0x19, 0xf8, 0x1a, 0x38, 0x1a, 0x78, 0x1a, 0xb6, 0x2a, 0xf6, 0x2b, 0x34, 0x2b, 0x74, 0x3b, 0x74, 0x6b, 0xf4 } },
	{ .type = PANEL_INIT_DCS_SHORT_PARAM, .delay_ms = 0, .len = 2, .data = { 0x9f, 0x0f } },
	{ .type = PANEL_INIT_DCS_SHORT_PARAM, .delay_ms = 0, .len = 2, .data = { 0xce, 0x22 } },
	{ .type = PANEL_INIT_DCS_SHORT_PARAM, .delay_ms = 0, .len = 2, .data = { 0x9f, 0x02 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 21, .data = { 0xb2, 0x00, 0xc1, 0x32, 0x32, 0x10, 0x10, 0x11, 0x12, 0x12, 0x12, 0x12, 0x12, 0x12, 0x20, 0x20, 0x78, 0x10, 0x10, 0x10, 0x10 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 4, .data = { 0xb7, 0x00, 0x40, 0x15 } },
	{ .type = PANEL_INIT_DCS_SHORT_PARAM, .delay_ms = 0, .len = 2, .data = { 0x9f, 0x01 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 10, .data = { 0xf0, 0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x00, 0x00, 0x90 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 3, .data = { 0xdf, 0xc5, 0x86 } },
	{ .type = PANEL_INIT_DCS_SHORT_PARAM, .delay_ms = 0, .len = 2, .data = { 0x9f, 0x02 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 6, .data = { 0xef, 0x00, 0x80, 0x87, 0x80, 0x93 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 4, .data = { 0xb4, 0x00, 0x01, 0x09 } },
	{ .type = PANEL_INIT_DCS_SHORT_PARAM, .delay_ms = 0, .len = 2, .data = { 0x9f, 0x04 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 6, .data = { 0xc5, 0x08, 0x20, 0xa8, 0x21, 0x99 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 6, .data = { 0xb5, 0x40, 0x17, 0x28, 0x1c, 0xa7 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 41, .data = { 0xe5, 0x0e, 0x51, 0x0e, 0x4f, 0x0e, 0x4e, 0x0e, 0x50, 0x08, 0x00, 0x08, 0x00, 0x08, 0x00, 0x08, 0x00, 0x08, 0x00, 0x08, 0x00, 0x0e, 0x4b, 0x0e, 0x3a, 0x0e, 0x30, 0x0e, 0x39, 0x08, 0x00, 0x08, 0x00, 0x08, 0x00, 0x08, 0x00, 0x08, 0x00, 0x08, 0x00 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 41, .data = { 0xe8, 0x0e, 0x4f, 0x0e, 0x48, 0x0e, 0x3e, 0x0e, 0x49, 0x08, 0x00, 0x08, 0x00, 0x08, 0x00, 0x08, 0x00, 0x08, 0x00, 0x08, 0x00, 0x0e, 0x3e, 0x0e, 0x38, 0x0e, 0x32, 0x0e, 0x3a, 0x08, 0x00, 0x08, 0x00, 0x08, 0x00, 0x08, 0x00, 0x08, 0x00, 0x08, 0x00 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 41, .data = { 0xeb, 0x0e, 0x2d, 0x0e, 0x23, 0x0e, 0x20, 0x0e, 0x25, 0x08, 0x00, 0x08, 0x00, 0x08, 0x00, 0x08, 0x00, 0x08, 0x00, 0x08, 0x00, 0x0e, 0x24, 0x0e, 0x1e, 0x0e, 0x15, 0x0e, 0x16, 0x08, 0x00, 0x08, 0x00, 0x08, 0x00, 0x08, 0x00, 0x08, 0x00, 0x08, 0x00 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 31, .data = { 0xcc, 0x21, 0x2d, 0x30, 0x33, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x2f, 0x2f, 0x2f, 0x2f, 0x2f, 0x2f, 0x2f, 0x2f, 0x2f, 0x2f } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 31, .data = { 0xcd, 0x21, 0x2d, 0x30, 0x33, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x2f, 0x2f, 0x2f, 0x2f, 0x2f, 0x2f, 0x2f, 0x2f, 0x2f, 0x2f } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 31, .data = { 0xce, 0x21, 0x2d, 0x30, 0x33, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x2f, 0x2f, 0x2f, 0x2f, 0x2f, 0x2f, 0x2f, 0x2f, 0x2f, 0x2f } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 31, .data = { 0xcf, 0x21, 0x2d, 0x30, 0x33, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x35, 0x2f, 0x2f, 0x2f, 0x2f, 0x2f, 0x2f, 0x2f, 0x2f, 0x2f, 0x2f } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 2, .data = { 0x9f, 0x0d } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 7, .data = { 0xe4, 0x02, 0x6b, 0x05, 0x00, 0x00, 0x00 } },
	{ .type = PANEL_INIT_DCS_SHORT_PARAM, .delay_ms = 0, .len = 2, .data = { 0x9f, 0x0f } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 6, .data = { 0xbc, 0x3b, 0x06, 0x00, 0x00, 0x00 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 2, .data = { 0x9b, 0x01 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 2, .data = { 0xbb, 0x59 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 2, .data = { 0x9b, 0x00 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 3, .data = { 0x51, 0x00, 0x00 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 2, .data = { 0x9f, 0x0f } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 2, .data = { 0xb3, 0x00 } },
	{ .type = PANEL_INIT_DCS_SHORT, .delay_ms = 0, .len = 1, .data = { 0x29 } },
	{ .type = PANEL_INIT_GENERIC, .delay_ms = 0, .len = 2, .data = { 0x9f, 0x00 } },
};

static int m55xq_init_sequence(struct panel_info *pinfo)
{
	struct mipi_dsi_multi_context dsi_ctx = { .dsi = pinfo->dsi };
	unsigned int i;

	pinfo->dsi->mode_flags |= MIPI_DSI_MODE_LPM;

	for (i = 0; i < ARRAY_SIZE(m55xq_init_cmds); i++) {
		const struct panel_init_cmd *cmd = &m55xq_init_cmds[i];
		ssize_t ret;
		u8 payload[ARRAY_SIZE(cmd->data)];

		memcpy(payload, cmd->data, cmd->len);
		/* 0x48 selects the panel frame rate: 0x00 = 60 Hz, 0x10 = 120 Hz. */
		if (cmd->len == 2 && payload[0] == 0x48)
			payload[1] = pinfo->desc->frame_rate_cmd;

		switch (cmd->type) {
		case PANEL_INIT_DCS_SHORT:
			ret = mipi_dsi_dcs_write(pinfo->dsi, payload[0], NULL, 0);
			break;
		case PANEL_INIT_DCS_SHORT_PARAM:
			ret = mipi_dsi_dcs_write(pinfo->dsi, payload[0],
						 &payload[1], cmd->len - 1);
			break;
		case PANEL_INIT_GENERIC:
		default:
			mipi_dsi_generic_write_multi(&dsi_ctx, payload, cmd->len);
			ret = dsi_ctx.accum_err;
			break;
		}

		if (ret < 0) {
			dsi_ctx.accum_err = ret;
			dev_err(&pinfo->dsi->dev,
				"failed to send init packet %d (%*ph): %zd\n",
				i, cmd->len, payload, ret);
			break;
		}

		if (cmd->delay_ms)
			mipi_dsi_msleep(&dsi_ctx, cmd->delay_ms);
	}

	return dsi_ctx.accum_err;
}

static void m55xq_reset(struct panel_info *pinfo)
{
	/* Stock sequence: high 6 ms, low 3 ms, high 20 ms. */
	gpiod_set_value_cansleep(pinfo->reset_gpio, 1);
	usleep_range(6000, 7000);
	gpiod_set_value_cansleep(pinfo->reset_gpio, 0);
	usleep_range(3000, 4000);
	gpiod_set_value_cansleep(pinfo->reset_gpio, 1);
	usleep_range(20000, 21000);
}

static const struct drm_display_mode m55xq_modes[] = {
	{
		/* 60Hz: 1080 x 2400, 1280 x 2484 total */
		.clock = (1080 + 92 + 8 + 100) * (2400 + 8 + 4 + 72) * 60 / 1000,
		.hdisplay = 1080,
		.hsync_start = 1080 + 100,
		.hsync_end = 1080 + 100 + 8,
		.htotal = 1080 + 100 + 8 + 92,
		.vdisplay = 2400,
		.vsync_start = 2400 + 72,
		.vsync_end = 2400 + 72 + 4,
		.vtotal = 2400 + 72 + 4 + 8,
	},
};

static struct panel_desc m55xq_desc = {
	.modes = m55xq_modes,
	.num_modes = ARRAY_SIZE(m55xq_modes),
	.width_mm = 70,
	.height_mm = 155,
	.bpc = 8,
	.lanes = 4,
	.format = MIPI_DSI_FMT_RGB888,
	.mode_flags = MIPI_DSI_MODE_NO_EOT_PACKET | MIPI_DSI_CLOCK_NON_CONTINUOUS |
			MIPI_DSI_MODE_LPM,
	.init_sequence = m55xq_init_sequence,
	.reset = m55xq_reset,
	.supplies = m55xq_supplies,
	.num_supplies = ARRAY_SIZE(m55xq_supplies),
	.brightness_max = 0x7ff,
	.power_on_delay_ms = 30,
	.power_off_delay_ms = 8,
	.frame_rate_cmd = 0x00,
	.dsc = {
		.dsc_version_major = 0x1,
		.dsc_version_minor = 0x1,
		.slice_height = 20,
		.slice_width = 540,
		.slice_count = 2,
		.bits_per_component = 8,
		.bits_per_pixel = 8 << 4,
		.block_pred_enable = true,
	},
};

static const struct drm_display_mode odin2portal_modes[] = {
	{
		/* 165Hz */
		.clock = (1080 + 98 + 1 + 23) * (1920 + 20 + 1 + 15) * 165 / 1000,
		.hdisplay = 1080,
		.hsync_start = 1080 + 98,
		.hsync_end = 1080 + 98 + 1,
		.htotal = 1080 + 98 + 1 + 23,
		.vdisplay = 1920,
		.vsync_start = 1920 + 20,
		.vsync_end = 1920 + 20 + 1,
		.vtotal = 1920 + 20 + 1 + 15,
	}
};

static const struct drm_display_mode thor_top_modes[] = {
	{
		/* 120Hz */
		.clock = (1080 + 24 + 1 + 24) * (1920 + 28 + 1 + 28) * 120 / 1000,
		.hdisplay = 1080,
		.hsync_start = 1080 + 24,
		.hsync_end = 1080 + 24 + 1,
		.htotal = 1080 + 24 + 1 + 24,
		.vdisplay = 1920,
		.vsync_start = 1920 + 28,
		.vsync_end = 1920 + 28 + 1,
		.vtotal = 1920 + 28 + 1 + 28,
	}
};

static struct panel_desc odin2portal_desc = {
	.modes = odin2portal_modes,
	.num_modes = ARRAY_SIZE(odin2portal_modes),
	.width_mm = 160,
	.height_mm = 89,
	.bpc = 8,
	.lanes = 4,
	.format = MIPI_DSI_FMT_RGB888,
	.mode_flags = MIPI_DSI_MODE_NO_EOT_PACKET | MIPI_DSI_CLOCK_NON_CONTINUOUS |
			MIPI_DSI_MODE_LPM,
	.init_sequence = icna3512_init_sequence,
	.supplies = panel_supplies,
	.num_supplies = ARRAY_SIZE(panel_supplies),
	.dsc = {
		.dsc_version_major = 0x1,
		.dsc_version_minor = 0x1,
		.slice_height = 20,
		.slice_width = 540,
		.slice_count = 2,
		.bits_per_component = 8,
		.bits_per_pixel = 8 << 4,
		.block_pred_enable = true,
	},
};

static struct panel_desc thor_top_desc = {
	.modes = thor_top_modes,
	.num_modes = ARRAY_SIZE(thor_top_modes),
	.width_mm = 136,
	.height_mm = 68,
	.bpc = 8,
	.lanes = 4,
	.format = MIPI_DSI_FMT_RGB888,
	.mode_flags =  MIPI_DSI_MODE_NO_EOT_PACKET | MIPI_DSI_CLOCK_NON_CONTINUOUS |
			MIPI_DSI_MODE_LPM,
	.init_sequence = icna3520_init_sequence,
	.supplies = panel_supplies,
	.num_supplies = ARRAY_SIZE(panel_supplies),
	.dsc = {
		.dsc_version_major = 0x1,
		.dsc_version_minor = 0x1,
		.slice_height = 12,
		.slice_width = 540,
		.slice_count = 2,
		.bits_per_component = 8,
		.bits_per_pixel = 8 << 4,
		.block_pred_enable = true,
	},
};

static void icna35xx_reset(struct panel_info *pinfo)
{
	gpiod_set_value_cansleep(pinfo->reset_gpio, 0);
	usleep_range(20000, 21000);
	gpiod_set_value_cansleep(pinfo->reset_gpio, 1);
	usleep_range(20000, 21000);
	gpiod_set_value_cansleep(pinfo->reset_gpio, 0);
	usleep_range(20000, 21000);
}

static int icna35xx_prepare(struct drm_panel *panel)
{
	struct panel_info *pinfo = to_panel_info(panel);
	int ret;

	ret = regulator_bulk_enable(pinfo->desc->num_supplies, pinfo->supplies);
	if (ret < 0) {
		dev_err(panel->dev, "failed to enable regulators: %d\n", ret);
		return ret;
	}

	if (pinfo->desc->power_on_delay_ms)
		msleep(pinfo->desc->power_on_delay_ms);

	if (pinfo->desc->reset)
		pinfo->desc->reset(pinfo);
	else
		icna35xx_reset(pinfo);

	ret = pinfo->desc->init_sequence(pinfo);
	if (ret < 0) {
		regulator_bulk_disable(pinfo->desc->num_supplies, pinfo->supplies);
		dev_err(panel->dev, "failed to initialize panel: %d\n", ret);
		return ret;
	}

	return 0;
}

static int icna35xx_disable(struct drm_panel *panel)
{
	struct panel_info *pinfo = to_panel_info(panel);
	struct mipi_dsi_multi_context dsi_ctx = { .dsi = pinfo->dsi };

	pinfo->dsi->mode_flags &= ~MIPI_DSI_MODE_LPM;

	mipi_dsi_dcs_set_display_off_multi(&dsi_ctx);
	mipi_dsi_msleep(&dsi_ctx, 50);
	mipi_dsi_dcs_enter_sleep_mode_multi(&dsi_ctx);
	mipi_dsi_msleep(&dsi_ctx, 120);

	return dsi_ctx.accum_err;
}

static int icna35xx_unprepare(struct drm_panel *panel)
{
	struct panel_info *pinfo = to_panel_info(panel);

	if (pinfo->desc->power_off_delay_ms)
		msleep(pinfo->desc->power_off_delay_ms);

	gpiod_set_value_cansleep(pinfo->reset_gpio, 1);
	regulator_bulk_disable(pinfo->desc->num_supplies, pinfo->supplies);

	return 0;
}

static int icna35xx_get_modes(struct drm_panel *panel,
			       struct drm_connector *connector)
{
	struct panel_info *pinfo = to_panel_info(panel);

	return drm_connector_helper_get_modes_fixed(connector, pinfo->desc->modes);
}

static enum drm_panel_orientation icna35xx_get_orientation(struct drm_panel *panel)
{
	struct panel_info *pinfo = to_panel_info(panel);

	return pinfo->orientation;
}

static const struct drm_panel_funcs icna35xx_panel_funcs = {
	.disable = icna35xx_disable,
	.prepare = icna35xx_prepare,
	.unprepare = icna35xx_unprepare,
	.get_modes = icna35xx_get_modes,
	.get_orientation = icna35xx_get_orientation,
};

static int icna35xx_bl_update_status(struct backlight_device *bl)
{
	struct mipi_dsi_device *dsi = bl_get_data(bl);
	u16 brightness = backlight_get_brightness(bl);
	int ret;

	dsi->mode_flags &= ~MIPI_DSI_MODE_LPM;

	ret = mipi_dsi_dcs_set_display_brightness_large(dsi, brightness);

	dsi->mode_flags |= MIPI_DSI_MODE_LPM;

	return ret;
}

static int icna35xx_bl_get_brightness(struct backlight_device *bl)
{
	struct mipi_dsi_device *dsi = bl_get_data(bl);
	u16 brightness;
	int ret;

	dsi->mode_flags &= ~MIPI_DSI_MODE_LPM;

	ret = mipi_dsi_dcs_get_display_brightness_large(dsi, &brightness);

	dsi->mode_flags |= MIPI_DSI_MODE_LPM;

	return ret < 0 ? ret : brightness;
}

static const struct backlight_ops icna35xx_bl_ops = {
	.update_status = icna35xx_bl_update_status,
	.get_brightness = icna35xx_bl_get_brightness,
};

static struct backlight_device *icna35xx_create_backlight(struct panel_info *pinfo)
{
	struct mipi_dsi_device *dsi = pinfo->dsi;
	struct device *dev = &dsi->dev;
	unsigned int max_brightness = pinfo->desc->brightness_max;
	struct backlight_properties props = {
		.type = BACKLIGHT_RAW,
	};

	if (!max_brightness)
		max_brightness = 4096;

	props.brightness = max_brightness;
	props.max_brightness = max_brightness;

	return devm_backlight_device_register(dev, dev_name(dev), dev, dsi,
					      &icna35xx_bl_ops, &props);
}

static int icna35xx_probe(struct mipi_dsi_device *dsi)
{
	struct device *dev = &dsi->dev;
	struct panel_info *pinfo;
	int ret;

	pinfo = devm_drm_panel_alloc(dev, __typeof(*pinfo), panel,
				     &icna35xx_panel_funcs,
				     DRM_MODE_CONNECTOR_DSI);
	if (IS_ERR(pinfo))
		return PTR_ERR(pinfo);

	pinfo->desc = (struct panel_desc *)of_device_get_match_data(dev);
	if (!pinfo->desc)
		return -ENODEV;

	if (pinfo->desc->supplies) {
		ret = devm_regulator_bulk_get_const(dev, pinfo->desc->num_supplies,
						    pinfo->desc->supplies,
						    &pinfo->supplies);
	} else {
		ret = devm_regulator_bulk_get_const(dev, ARRAY_SIZE(panel_supplies),
						    panel_supplies, &pinfo->supplies);
	}
	if (ret < 0)
		return dev_err_probe(dev, ret, "Failed to get regulators\n");

	pinfo->reset_gpio = devm_gpiod_get(dev, "reset", GPIOD_OUT_LOW);
	if (IS_ERR(pinfo->reset_gpio))
		return dev_err_probe(dev, PTR_ERR(pinfo->reset_gpio), "failed to get reset gpio\n");

	pinfo->dsi = dsi;
	mipi_dsi_set_drvdata(dsi, pinfo);

	ret = drm_of_get_panel_orientation(dev->of_node, &pinfo->orientation);
	if (ret < 0) {
		dev_err(dev, "%pOF: failed to get orientation %d\n", dev->of_node, ret);
		return ret;
	}

	pinfo->panel.prepare_prev_first = true;

	pinfo->panel.backlight = icna35xx_create_backlight(pinfo);
	if (IS_ERR(pinfo->panel.backlight))
		return dev_err_probe(dev, PTR_ERR(pinfo->panel.backlight),
				     "Failed to create backlight\n");

	ret = devm_drm_panel_add(dev, &pinfo->panel);
	if (ret)
		return ret;

	pinfo->dsi->lanes = pinfo->desc->lanes;
	pinfo->dsi->format = pinfo->desc->format;
	pinfo->dsi->mode_flags = pinfo->desc->mode_flags;
	pinfo->dsi->dsc = &pinfo->desc->dsc;

	return devm_mipi_dsi_attach(dev, dsi);
}

static const struct of_device_id icna35xx_of_match[] = {
	{ .compatible = "samsung,m55xq-panel", .data = &m55xq_desc },
	{ .compatible = "ayaneo,pocketds-panel-top", .data = &odin2portal_desc },
	{ .compatible = "ayntec,odin2portal-panel", .data = &odin2portal_desc },
	{ .compatible = "ayntec,odin3-panel", .data = &thor_top_desc },
	{ .compatible = "ayntec,thor-panel-top", .data = &thor_top_desc },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, icna35xx_of_match);

static struct mipi_dsi_driver icna35xx_driver = {
	.probe = icna35xx_probe,
	.driver = {
		.name = "panel-chipone-icna35xx",
		.of_match_table = icna35xx_of_match,
	},
};
module_mipi_dsi_driver(icna35xx_driver);

MODULE_AUTHOR("Teguh Sobirin <teguh@sobir.in>");
MODULE_DESCRIPTION("DRM driver for Chipone ICNA35XX based MIPI DSI panels");
MODULE_LICENSE("GPL");
