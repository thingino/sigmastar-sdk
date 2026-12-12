// SPDX-License-Identifier: GPL-2.0
/* Copyright (c) 2026 the thingino SigmaStar port contributors */
/*
 * GalaxyCore GC4653 sensor driver for the SigmaStar Infinity6C: 2560x1440,
 * 10-bit raw over 2-lane MIPI CSI-2, one linear mode.
 */

#define SENSOR_DRV_LICENSE "GPL"

#include "drv_sensor_common.h"
#include "sensor_i2c_api.h"
#include "drv_sensor.h"

SENSOR_DRV_ENTRY_IMPL_BEGIN_EX(gc4653);

#define GC4653_I2C_ADDR		0x52
#define GC4653_I2C_SPEED	200000
#define GC4653_LANES		2

#define GC4653_LINE_NS		22222		/* one line, ns */
#define GC4653_BASE_VTS		1500		/* lines per frame at 30 fps */
#define GC4653_BASE_FPS		30
#define GC4653_MIN_FPS		5
#define GC4653_MAX_FPS		30
#define GC4653_VTS_MARGIN	4		/* exposure must stay this far below VTS */

#define GC4653_MIN_GAIN		1024		/* 1024 = 1x */
#define GC4653_MAX_GAIN		794624

#define GC4653_INIT_RETRIES	10
#define GC4653_ID_RETRIES	3

/* Shadow sizes and positions. */
#define GC4653_EXPO_N		2
#define GC4653_VTS_N		2
#define GC4653_GAIN_N		7
#define GC4653_MIRROR_N		1

#define GAIN_IDX_0519		1
#define GAIN_IDX_02D9		2
#define GAIN_IDX_DGAIN_HI	5
#define GAIN_IDX_DGAIN_LO	6

typedef struct {
	I2C_ARRAY expo[GC4653_EXPO_N];
	I2C_ARRAY vts[GC4653_VTS_N];
	I2C_ARRAY gain[GC4653_GAIN_N];
	I2C_ARRAY mirror[GC4653_MIRROR_N];
	u32 fr_vts;		/* VTS the frame rate asks for */
	u32 fps;		/* as last given to set-frame-rate */
	u32 lines;		/* exposure in lines, as last set */
	u32 req_gain;		/* as last requested */
	bool ae_dirty;		/* exposure, gain or VTS waits for the next frame */
	bool mirror_dirty;
} gc4653_params;

static const I2C_ARRAY gc4653_init_regs[] = {
	{ 0x03fe, 0xf0 }, { 0x03fe, 0x00 }, { 0x0317, 0x00 }, { 0x0320, 0x77 },
	{ 0x0324, 0xc8 }, { 0x0325, 0x06 }, { 0x0326, 0x60 }, { 0x0327, 0x03 },
	{ 0x0334, 0x40 }, { 0x0336, 0x60 }, { 0x0337, 0x82 }, { 0x0315, 0x25 },
	{ 0x031c, 0xc6 }, { 0x0287, 0x18 }, { 0x0084, 0x00 }, { 0x0087, 0x50 },
	{ 0x029d, 0x08 }, { 0x0290, 0x00 }, { 0x0340, 0x05 }, { 0x0341, 0xdc },
	{ 0x0345, 0x06 }, { 0x034b, 0xb0 }, { 0x0352, 0x08 }, { 0x0354, 0x08 },
	{ 0x02d1, 0xb0 }, { 0x023c, 0x05 }, { 0x0223, 0xfb }, { 0x0232, 0xc4 },
	{ 0x0279, 0x53 }, { 0x02d3, 0x01 }, { 0x0243, 0x06 }, { 0x02ce, 0xbf },
	{ 0x02ee, 0x30 }, { 0x026f, 0x70 }, { 0x0257, 0x09 }, { 0x0211, 0x02 },
	{ 0x0219, 0x09 }, { 0x023f, 0x2d }, { 0x0518, 0x00 }, { 0x0519, 0x01 },
	{ 0x0515, 0x08 }, { 0x02d9, 0x3f }, { 0x02da, 0x02 }, { 0x02db, 0xe8 },
	{ 0x02e6, 0x20 }, { 0x021b, 0x10 }, { 0x0252, 0x22 }, { 0x024e, 0x22 },
	{ 0x02c4, 0x01 }, { 0x021d, 0x07 }, { 0x024a, 0x01 }, { 0x02ca, 0x02 },
	{ 0x0262, 0x10 }, { 0x029a, 0x20 }, { 0x021c, 0x0e }, { 0x0298, 0x03 },
	{ 0x029c, 0x00 }, { 0x027e, 0x14 }, { 0x02c2, 0x10 }, { 0x0540, 0x20 },
	{ 0x0546, 0x01 }, { 0x0548, 0x01 }, { 0x0544, 0x01 }, { 0x0242, 0x1b },
	{ 0x02c0, 0x1b }, { 0x02c3, 0x20 }, { 0x02e4, 0x10 }, { 0x022e, 0x00 },
	{ 0x027b, 0x3f }, { 0x0269, 0x0f }, { 0x02d2, 0x40 }, { 0x027c, 0x08 },
	{ 0x023a, 0x2e }, { 0x0245, 0xce }, { 0x0530, 0x20 }, { 0x0531, 0x02 },
	{ 0x0228, 0x28 }, { 0x02ab, 0x00 }, { 0x0250, 0x00 }, { 0x0221, 0x28 },
	{ 0x02ac, 0x00 }, { 0x02a5, 0x02 }, { 0x0260, 0x0b }, { 0x0216, 0x04 },
	{ 0x0299, 0x1c }, { 0x02bb, 0x0d }, { 0x02a3, 0x02 }, { 0x02a4, 0x02 },
	{ 0x021e, 0x02 }, { 0x024f, 0x08 }, { 0x028c, 0x08 }, { 0x0532, 0x3f },
	{ 0x0533, 0x02 }, { 0x0277, 0x38 }, { 0x0276, 0x60 }, { 0x0239, 0xc0 },
	{ 0x0202, 0x05 }, { 0x0203, 0xd0 }, { 0x0205, 0xc0 }, { 0x02b0, 0x60 },
	{ 0x0002, 0xa9 }, { 0x0004, 0x01 }, { 0x0342, 0x06 }, { 0x0343, 0x40 },
	{ 0x03fe, 0x10 }, { 0x03fe, 0x00 }, { 0x0106, 0x78 }, { 0x0108, 0x0c },
	{ 0x0114, 0x01 }, { 0x0115, 0x12 }, { 0x0180, 0x46 }, { 0x0181, 0x30 },
	{ 0x0182, 0x05 }, { 0x0185, 0x01 }, { 0x03fe, 0x10 }, { 0x03fe, 0x00 },
	{ 0x0100, 0x09 },
};

/* Initial shadow contents. */
static const I2C_ARRAY gc4653_expo_tpl[GC4653_EXPO_N] = {
	{ 0x0203, 0xd0 },	/* lines 7:0 */
	{ 0x0202, 0x05 },	/* lines 13:8 */
};

static const I2C_ARRAY gc4653_vts_tpl[GC4653_VTS_N] = {
	{ 0x0340, 0x05 },	/* VTS 13:8 */
	{ 0x0341, 0xdc },	/* VTS 7:0 */
};

static const I2C_ARRAY gc4653_gain_tpl[GC4653_GAIN_N] = {
	{ 0x02b3, 0x00 },
	{ 0x0519, 0x04 },
	{ 0x02d9, 0x42 },
	{ 0x02b8, 0x01 },
	{ 0x02b9, 0x00 },
	{ 0x020e, 0x01 },	/* digital gain, integer part */
	{ 0x020f, 0x00 },	/* digital gain, fraction << 2 */
};

static const I2C_ARRAY gc4653_mirror_tpl[GC4653_MIRROR_N] = {
	{ 0x0101, 0x00 },
};

/* One analog gain step: its gain and the values for 0x02b3, 0x0519, 0x02d9, 0x02b8, 0x02b9. */
struct gc4653_gain_row {
	u32 gain;
	u8 val[5];
};

static const struct gc4653_gain_row gc4653_gain_table[] = {
	{  1024, { 0x00, 0x04, 0x42, 0x01, 0x00 } },
	{  1213, { 0x20, 0x05, 0x43, 0x01, 0x0b } },
	{  1434, { 0x01, 0x04, 0x42, 0x01, 0x19 } },
	{  1699, { 0x21, 0x05, 0x43, 0x01, 0x2a } },
	{  2048, { 0x02, 0x04, 0x42, 0x02, 0x00 } },
	{  2427, { 0x22, 0x05, 0x43, 0x02, 0x17 } },
	{  2867, { 0x03, 0x05, 0x43, 0x02, 0x33 } },
	{  3398, { 0x23, 0x06, 0x44, 0x03, 0x14 } },
	{  4096, { 0x04, 0x06, 0x44, 0x04, 0x00 } },
	{  4854, { 0x24, 0x08, 0x46, 0x04, 0x2f } },
	{  5734, { 0x05, 0x08, 0x46, 0x05, 0x26 } },
	{  6795, { 0x25, 0x0a, 0x48, 0x06, 0x28 } },
	{  8192, { 0x06, 0x0c, 0x4a, 0x08, 0x00 } },
	{  9708, { 0x26, 0x0d, 0x4b, 0x09, 0x1e } },
	{ 11469, { 0x46, 0x0f, 0x4d, 0x0b, 0x0c } },
	{ 13591, { 0x66, 0x11, 0x4f, 0x0d, 0x11 } },
	{ 16384, { 0x0e, 0x13, 0x51, 0x10, 0x00 } },
	{ 19415, { 0x2e, 0x16, 0x54, 0x12, 0x3d } },
	{ 22938, { 0x4e, 0x19, 0x57, 0x16, 0x19 } },
	{ 27181, { 0x6e, 0x1b, 0x59, 0x1a, 0x22 } },
	{ 32768, { 0x1e, 0x1e, 0x5c, 0x20, 0x00 } },
	{ 38830, { 0x3e, 0x21, 0x5f, 0x25, 0x3a } },
	{ 45875, { 0x5e, 0x25, 0x63, 0x2c, 0x33 } },
	{ 54362, { 0x7e, 0x29, 0x67, 0x35, 0x05 } },
	{ 65536, { 0x9e, 0x2d, 0x6b, 0x40, 0x00 } },
	{ 77660, { 0xbe, 0x40, 0x78, 0x4b, 0x35 } },
};

/* 0x0101 values per orientation. */
#define GC4653_MIRROR_M0F0	0x03
#define GC4653_MIRROR_M1F0	0x02
#define GC4653_MIRROR_M0F1	0x01
#define GC4653_MIRROR_M1F1	0x00

static inline gc4653_params *gc4653_priv(ms_cus_sensor *handle)
{
	return (gc4653_params *)handle->private_data;
}

static inline int gc4653_write(ms_cus_sensor *handle, u16 reg, u16 val)
{
	return handle->i2c_bus->i2c_tx(handle->i2c_bus, &handle->i2c_cfg, reg, val);
}

static inline int gc4653_write_array(ms_cus_sensor *handle, I2C_ARRAY *regs, u32 n)
{
	return handle->i2c_bus->i2c_array_tx(handle->i2c_bus, &handle->i2c_cfg, regs, n);
}

static int gc4653_poweron(ms_cus_sensor *handle, u32 idx)
{
	ISensorIfAPI *sif = handle->sensor_if_api;
	u32 lanes = handle->interface_attr.attr_mipi.mipi_lane_num;

	sif->SetIOPad(idx, handle->sif_bus, lanes);
	sif->SetCSI_Clk(idx, CUS_CSI_CLK_216M);
	sif->SetCSI_Lane(idx, lanes, 1);
	sif->SetCSI_LongPacketType(idx, 0, 0x1C00, 0);

	sif->PowerOff(idx, (snr_pol)!handle->pwdn_POLARITY);
	SENSOR_USLEEP(1000);
	sif->Reset(idx, handle->reset_POLARITY);
	SENSOR_USLEEP(1000);
	sif->PowerOff(idx, handle->pwdn_POLARITY);
	SENSOR_USLEEP(1000);
	sif->Reset(idx, (snr_pol)!handle->reset_POLARITY);
	SENSOR_USLEEP(1000);

	sif->MCLK(idx, 1, (CUS_MCLK_FREQ)handle->mclk);
	SENSOR_USLEEP(5000);
	return SUCCESS;
}

static int gc4653_poweroff(ms_cus_sensor *handle, u32 idx)
{
	ISensorIfAPI *sif = handle->sensor_if_api;

	sif->PowerOff(idx, (snr_pol)!handle->pwdn_POLARITY);
	sif->Reset(idx, handle->reset_POLARITY);
	SENSOR_USLEEP(1000);
	sif->SetCSI_Clk(idx, CUS_CSI_CLK_DISABLE);
	sif->MCLK(idx, 0, (CUS_MCLK_FREQ)handle->mclk);
	return SUCCESS;
}

static int gc4653_get_sensor_id(ms_cus_sensor *handle, u32 *id)
{
	I2C_ARRAY regs[2] = {
		{ 0x03f0, 0 },
		{ 0x03f1, 0 },
	};
	static const u16 expect[2] = { 0x46, 0x53 };
	int tries, i;

	*id = 0;

	for (tries = 0; tries < GC4653_ID_RETRIES; tries++) {
		if (handle->i2c_bus->i2c_array_rx(handle->i2c_bus, &handle->i2c_cfg,
						  regs, ARRAY_SIZE(regs)) == SUCCESS)
			break;
	}
	if (tries == GC4653_ID_RETRIES)
		return FAIL;

	for (i = 0; i < ARRAY_SIZE(regs); i++) {
		if (regs[i].data != expect[i])
			return FAIL;
		*id = (*id + regs[i].data) << 8;
	}
	*id >>= 8;
	return SUCCESS;
}

/* Fills the VTS shadow (14 bits over two registers). */
static void gc4653_fill_vts(gc4653_params *p, u32 vts)
{
	p->vts[0].data = (vts >> 8) & 0x3f;
	p->vts[1].data = vts & 0xff;
}

static int gc4653_set_ae_usecs(ms_cus_sensor *handle, u32 us)
{
	gc4653_params *p = gc4653_priv(handle);
	u32 lines, vts;

	lines = (1000 * us) / GC4653_LINE_NS;
	if (lines < 1)
		lines = 1;

	if (lines > p->fr_vts - GC4653_VTS_MARGIN)
		vts = lines + GC4653_VTS_MARGIN;
	else
		vts = p->fr_vts;

	p->lines = lines;
	p->expo[0].data = lines & 0xff;
	p->expo[1].data = (lines >> 8) & 0x3f;
	gc4653_fill_vts(p, vts);
	p->ae_dirty = true;
	return SUCCESS;
}

static int gc4653_get_ae_usecs(ms_cus_sensor *handle, u32 *us)
{
	gc4653_params *p = gc4653_priv(handle);
	u32 lines;

	lines = (p->expo[0].data & 0xff) | ((p->expo[1].data & 0x3f) << 8);
	*us = (lines * GC4653_LINE_NS) / 1000;
	return SUCCESS;
}

static int gc4653_get_fps(ms_cus_sensor *handle)
{
	return gc4653_priv(handle)->fps;
}

static int gc4653_set_fps(ms_cus_sensor *handle, u32 fps)
{
	gc4653_params *p = gc4653_priv(handle);
	u32 vts;

	if (fps >= GC4653_MIN_FPS && fps <= GC4653_MAX_FPS)
		vts = (GC4653_BASE_VTS * GC4653_BASE_FPS) / fps;
	else if (fps >= GC4653_MIN_FPS * 1000 && fps <= GC4653_MAX_FPS * 1000)
		vts = (GC4653_BASE_VTS * GC4653_BASE_FPS * 1000) / fps;	/* milli-fps */
	else
		return FAIL;

	p->fps = fps;
	p->fr_vts = vts;

	if (p->lines > vts - GC4653_VTS_MARGIN)
		gc4653_fill_vts(p, p->lines + GC4653_VTS_MARGIN);
	else
		gc4653_fill_vts(p, vts);
	p->ae_dirty = true;
	return SUCCESS;
}

static int gc4653_set_ae_gain(ms_cus_sensor *handle, u32 gain)
{
	gc4653_params *p = gc4653_priv(handle);
	const struct gc4653_gain_row *row = &gc4653_gain_table[ARRAY_SIZE(gc4653_gain_table) - 1];
	u32 dgain;
	int i;

	p->req_gain = gain;

	if (gain < GC4653_MIN_GAIN)
		gain = GC4653_MIN_GAIN;
	else if (gain > GC4653_MAX_GAIN)
		gain = GC4653_MAX_GAIN;

	/* The analog step at or below the gain; the last one covers the rest. */
	for (i = 1; i < ARRAY_SIZE(gc4653_gain_table); i++) {
		if (gain >= gc4653_gain_table[i - 1].gain && gain < gc4653_gain_table[i].gain) {
			row = &gc4653_gain_table[i - 1];
			break;
		}
	}

	/* Digital gain makes up the remainder, in 1/64 steps. */
	dgain = (gain * 64) / row->gain;

	for (i = 0; i < ARRAY_SIZE(row->val); i++)
		p->gain[i].data = row->val[i];
	p->gain[GAIN_IDX_DGAIN_HI].data = (u8)(dgain >> 6);
	p->gain[GAIN_IDX_DGAIN_LO].data = (u8)((dgain & 0x3f) << 2);
	p->ae_dirty = true;
	return SUCCESS;
}

static int gc4653_get_ae_gain(ms_cus_sensor *handle, u32 *gain)
{
	gc4653_params *p = gc4653_priv(handle);
	u32 again = 1024, dgain;
	int i;

	/* Matches each row's first two columns against the 0x0519 and 0x02d9 shadows. */
	for (i = 0; i < ARRAY_SIZE(gc4653_gain_table); i++) {
		if (gc4653_gain_table[i].val[0] == p->gain[GAIN_IDX_0519].data &&
		    gc4653_gain_table[i].val[1] == p->gain[GAIN_IDX_02D9].data) {
			again = gc4653_gain_table[i].gain;
			break;
		}
	}

	dgain = ((p->gain[GAIN_IDX_DGAIN_HI].data & 0x0f) * 64) +
		(p->gain[GAIN_IDX_DGAIN_LO].data >> 2);
	*gain = (again * dgain) / 64;
	return SUCCESS;
}

static int gc4653_get_ae_minmax_usecs(ms_cus_sensor *handle, u32 *min, u32 *max)
{
	*min = 30;
	*max = 1000000 / GC4653_MIN_FPS;
	return SUCCESS;
}

static int gc4653_get_ae_minmax_gain(ms_cus_sensor *handle, u32 *min, u32 *max)
{
	*min = handle->sat_mingain;
	*max = GC4653_MAX_GAIN;
	return SUCCESS;
}

static int gc4653_get_shutter_info(ms_cus_sensor *handle, CUS_SHUTTER_INFO *info)
{
	info->max = 1000000000 / GC4653_MIN_FPS;
	info->min = GC4653_LINE_NS;
	info->step = GC4653_LINE_NS;
	return SUCCESS;
}

static int gc4653_ae_status_notify(ms_cus_sensor *handle, CUS_CAMSENSOR_AE_STATUS_NOTIFY status)
{
	gc4653_params *p = gc4653_priv(handle);

	if (status != CUS_FRAME_ACTIVE)
		return SUCCESS;

	if (p->mirror_dirty) {
		gc4653_write_array(handle, p->mirror, GC4653_MIRROR_N);
		p->mirror_dirty = false;
	}
	if (p->ae_dirty) {
		gc4653_write_array(handle, p->gain, GC4653_GAIN_N);
		gc4653_write_array(handle, p->expo, GC4653_EXPO_N);
		gc4653_write_array(handle, p->vts, GC4653_VTS_N);
		p->ae_dirty = false;
	}
	return SUCCESS;
}

static int gc4653_init(ms_cus_sensor *handle)
{
	int i, tries;

	for (i = 0; i < ARRAY_SIZE(gc4653_init_regs); i++) {
		tries = 0;
		while (gc4653_write(handle, gc4653_init_regs[i].reg,
				    gc4653_init_regs[i].data) != SUCCESS) {
			if (++tries >= GC4653_INIT_RETRIES)
				return FAIL;
			SENSOR_MSLEEP(10);
		}
	}

	/* Start at 1x gain and 30 ms, and send them now. */
	gc4653_set_ae_gain(handle, 1024);
	gc4653_set_ae_usecs(handle, 30000);
	gc4653_ae_status_notify(handle, CUS_FRAME_ACTIVE);
	return SUCCESS;
}

static int gc4653_release(ms_cus_sensor *handle)
{
	return SUCCESS;
}

static int gc4653_set_pattern_mode(ms_cus_sensor *handle, u32 mode)
{
	return SUCCESS;
}

static int gc4653_set_cali_gain_linearity(ms_cus_sensor *handle, CUS_GAIN_GAP_ARRAY *gap, u32 num)
{
	return SUCCESS;
}

static int gc4653_get_orien(ms_cus_sensor *handle, CUS_CAMSENSOR_ORIT *orit)
{
	/* Decodes the register's initial value, not the shadow. */
	switch (gc4653_mirror_tpl[0].data) {
	case GC4653_MIRROR_M0F0:
		*orit = CUS_ORIT_M0F0;
		break;
	case GC4653_MIRROR_M1F0:
		*orit = CUS_ORIT_M1F0;
		break;
	case GC4653_MIRROR_M0F1:
		*orit = CUS_ORIT_M0F1;
		break;
	case GC4653_MIRROR_M1F1:
		*orit = CUS_ORIT_M1F1;
		break;
	}
	return SUCCESS;
}

static int gc4653_set_orien(ms_cus_sensor *handle, CUS_CAMSENSOR_ORIT orit)
{
	gc4653_params *p = gc4653_priv(handle);
	u16 val;

	switch (orit) {
	case CUS_ORIT_M0F0:
		val = GC4653_MIRROR_M0F0;
		break;
	case CUS_ORIT_M1F0:
		val = GC4653_MIRROR_M1F0;
		break;
	case CUS_ORIT_M0F1:
		val = GC4653_MIRROR_M0F1;
		break;
	case CUS_ORIT_M1F1:
		val = GC4653_MIRROR_M1F1;
		break;
	default:
		return SUCCESS;
	}

	p->mirror[0].data = val;
	p->mirror_dirty = true;
	return SUCCESS;
}

static int gc4653_get_video_res_num(ms_cus_sensor *handle, u32 *num)
{
	*num = handle->video_res_supported.num_res;
	return SUCCESS;
}

static int gc4653_get_video_res(ms_cus_sensor *handle, u32 res_idx, cus_camsensor_res **res)
{
	if (res_idx >= handle->video_res_supported.num_res)
		return FAIL;

	*res = &handle->video_res_supported.res[res_idx];
	return SUCCESS;
}

static int gc4653_get_cur_video_res(ms_cus_sensor *handle, u32 *cur_idx, cus_camsensor_res **res)
{
	*cur_idx = handle->video_res_supported.ulcur_res;
	if (*cur_idx >= handle->video_res_supported.num_res)
		return FAIL;

	*res = &handle->video_res_supported.res[*cur_idx];
	return SUCCESS;
}

static int gc4653_set_video_res(ms_cus_sensor *handle, u32 res_idx)
{
	if (res_idx >= handle->video_res_supported.num_res)
		return FAIL;

	switch (res_idx) {
	case 0:
		handle->video_res_supported.ulcur_res = 0;
		handle->pCus_sensor_init = gc4653_init;
		break;
	default:
		break;
	}
	return SUCCESS;
}

static int gc4653_init_handle(ms_cus_sensor *handle)
{
	gc4653_params *p;
	cus_camsensor_res *res;
	snr_mipi_attr *mipi;

	if (!handle)
		return FAIL;

	p = gc4653_priv(handle);
	if (!p) {
		SENSOR_EMSG("[%s] private data is not allocated\n", __func__);
		return FAIL;
	}

	memcpy(p->expo, gc4653_expo_tpl, sizeof(p->expo));
	memcpy(p->vts, gc4653_vts_tpl, sizeof(p->vts));
	memcpy(p->gain, gc4653_gain_tpl, sizeof(p->gain));
	memcpy(p->mirror, gc4653_mirror_tpl, sizeof(p->mirror));

	strscpy(handle->model_id, "gc4653_MIPI", sizeof(handle->model_id));

	handle->isp_type = ISP_EXT;
	handle->sif_bus = CUS_SENIF_BUS_MIPI;
	handle->data_prec = CUS_DATAPRECISION_10;
	handle->data_mode = CUS_SEN_10TO12_9000;
	handle->bayer_id = CUS_BAYER_GR;
	handle->RGBIR_id = CUS_RGBIR_NONE;
	handle->orient = CUS_ORIT_M0F0;

	mipi = &handle->interface_attr.attr_mipi;
	mipi->mipi_lane_num = GC4653_LANES;
	mipi->mipi_data_format = CUS_SEN_INPUT_FORMAT_RGB;
	mipi->mipi_yuv_order = 0;
	mipi->mipi_hsync_mode = PACKET_HEADER_EDGE1;
	mipi->mipi_hdr_mode = CUS_HDR_MODE_NONE;
	mipi->mipi_hdr_virtual_channel_num = 0;

	/* One mode; its description is left empty. */
	handle->video_res_supported.num_res = 1;
	handle->video_res_supported.ulcur_res = 0;
	res = &handle->video_res_supported.res[0];
	res->width = 2560;
	res->height = 1440;
	res->max_fps = GC4653_MAX_FPS;
	res->min_fps = GC4653_MIN_FPS;
	res->crop_start_x = 0;
	res->crop_start_y = 0;
	res->nOutputWidth = 2560;
	res->nOutputHeight = 1440;

	handle->i2c_cfg.mode = I2C_NORMAL_MODE;
	handle->i2c_cfg.fmt = I2C_FMT_A16D8;
	handle->i2c_cfg.address = GC4653_I2C_ADDR;
	handle->i2c_cfg.speed = GC4653_I2C_SPEED;

	handle->mclk = CUS_CMU_CLK_27MHZ;

	handle->pwdn_POLARITY = CUS_CLK_POL_POS;
	handle->reset_POLARITY = CUS_CLK_POL_NEG;
	handle->VSYNC_POLARITY = CUS_CLK_POL_NEG;
	handle->HSYNC_POLARITY = CUS_CLK_POL_NEG;
	handle->PCLK_POLARITY = CUS_CLK_POL_POS;

	handle->ae_gain_delay = 2;
	handle->ae_shutter_delay = 2;
	handle->ae_gain_ctrl_num = 1;
	handle->ae_shutter_ctrl_num = 1;
	handle->sat_mingain = GC4653_MIN_GAIN;

	handle->pCus_sensor_poweron = gc4653_poweron;
	handle->pCus_sensor_poweroff = gc4653_poweroff;
	handle->pCus_sensor_init = gc4653_init;
	handle->pCus_sensor_release = gc4653_release;
	handle->pCus_sensor_GetSensorID = gc4653_get_sensor_id;
	handle->pCus_sensor_GetVideoResNum = gc4653_get_video_res_num;
	handle->pCus_sensor_GetVideoRes = gc4653_get_video_res;
	handle->pCus_sensor_GetCurVideoRes = gc4653_get_cur_video_res;
	handle->pCus_sensor_SetVideoRes = gc4653_set_video_res;
	handle->pCus_sensor_GetOrien = gc4653_get_orien;
	handle->pCus_sensor_SetOrien = gc4653_set_orien;
	handle->pCus_sensor_GetFPS = gc4653_get_fps;
	handle->pCus_sensor_SetFPS = gc4653_set_fps;
	handle->pCus_sensor_SetPatternMode = gc4653_set_pattern_mode;
	handle->pCus_sensor_AEStatusNotify = gc4653_ae_status_notify;
	handle->pCus_sensor_GetAEUSecs = gc4653_get_ae_usecs;
	handle->pCus_sensor_SetAEUSecs = gc4653_set_ae_usecs;
	handle->pCus_sensor_GetAEGain = gc4653_get_ae_gain;
	handle->pCus_sensor_SetAEGain = gc4653_set_ae_gain;
	handle->pCus_sensor_GetAEMinMaxGain = gc4653_get_ae_minmax_gain;
	handle->pCus_sensor_GetAEMinMaxUSecs = gc4653_get_ae_minmax_usecs;
	handle->pCus_sensor_setCaliData_gain_linearity = gc4653_set_cali_gain_linearity;
	handle->pCus_sensor_GetShutterInfo = gc4653_get_shutter_info;

	p->fr_vts = GC4653_BASE_VTS;
	p->fps = GC4653_BASE_FPS;
	p->lines = 100;
	p->ae_dirty = false;
	p->mirror_dirty = false;
	return SUCCESS;
}

SENSOR_DRV_ENTRY_IMPL_END_EX(gc4653, gc4653_init_handle, NULL, NULL, gc4653_params);
