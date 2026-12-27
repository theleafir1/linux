// SPDX-License-Identifier: GPL-2.0
/*
 * V4L2 sensor driver for the Sony IMX615
 *
 * A single mode is supported. The register tables were taken from the sensor
 * module data of the Realme GT Master Edition vendor firmware.
 */

#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/pm_runtime.h>
#include <linux/regulator/consumer.h>

#include <media/v4l2-cci.h>
#include <media/v4l2-ctrls.h>
#include <media/v4l2-fwnode.h>
#include <media/v4l2-subdev.h>

#define IMX615_MCLK_FREQ		24000000
#define IMX615_LINK_FREQ		343000000
#define IMX615_PIXEL_RATE		290400000
#define IMX615_DATA_LANES		4

#define IMX615_WIDTH		3280
#define IMX615_HEIGHT		2464
#define IMX615_LINE_LENGTH	3768
#define IMX615_FRAME_LENGTH	2568

#define IMX615_REG_CHIP_ID	CCI_REG16(0x0016)
#define IMX615_CHIP_ID		0x0615

#define IMX615_EXPOSURE_MIN	4
#define IMX615_EXPOSURE_MARGIN	48
#define IMX615_GAIN_MIN		0
#define IMX615_GAIN_MAX		960
#define IMX615_GAIN_STEP		1

static const struct cci_reg_sequence imx615_init_regs[] = {
	{ CCI_REG8(0x0136), 0x18 },
	{ CCI_REG8(0x0137), 0x00 },
	{ CCI_REG8(0x3c7e), 0x03 },
	{ CCI_REG8(0x3c7f), 0x01 },
	{ CCI_REG8(0x0111), 0x02 },
	{ CCI_REG8(0x380c), 0x00 },
	{ CCI_REG8(0x3c00), 0x01 },
	{ CCI_REG8(0x3c01), 0x00 },
	{ CCI_REG8(0x3c02), 0x00 },
	{ CCI_REG8(0x3c03), 0x03 },
	{ CCI_REG8(0x3c04), 0xff },
	{ CCI_REG8(0x3c05), 0x01 },
	{ CCI_REG8(0x3c06), 0x00 },
	{ CCI_REG8(0x3c07), 0x00 },
	{ CCI_REG8(0x3c08), 0x03 },
	{ CCI_REG8(0x3c09), 0xff },
	{ CCI_REG8(0x3c0a), 0x00 },
	{ CCI_REG8(0x3c0b), 0x00 },
	{ CCI_REG8(0x3c0c), 0x10 },
	{ CCI_REG8(0x3c0d), 0x10 },
	{ CCI_REG8(0x3c0e), 0x10 },
	{ CCI_REG8(0x3c0f), 0x10 },
	{ CCI_REG8(0x3c10), 0x10 },
	{ CCI_REG8(0x3c11), 0x20 },
	{ CCI_REG8(0x3c15), 0x00 },
	{ CCI_REG8(0x3c16), 0x00 },
	{ CCI_REG8(0x3c17), 0x01 },
	{ CCI_REG8(0x3c18), 0x00 },
	{ CCI_REG8(0x3c19), 0x01 },
	{ CCI_REG8(0x3c1a), 0x00 },
	{ CCI_REG8(0x3c1b), 0x01 },
	{ CCI_REG8(0x3c1c), 0x00 },
	{ CCI_REG8(0x3c1d), 0x01 },
	{ CCI_REG8(0x3c1e), 0x00 },
	{ CCI_REG8(0x3c1f), 0x00 },
	{ CCI_REG8(0x3f89), 0x01 },
	{ CCI_REG8(0x3f8f), 0x01 },
	{ CCI_REG8(0x53b9), 0x01 },
	{ CCI_REG8(0x62c4), 0x04 },
	{ CCI_REG8(0x658f), 0x07 },
	{ CCI_REG8(0x6590), 0x05 },
	{ CCI_REG8(0x6591), 0x07 },
	{ CCI_REG8(0x6592), 0x05 },
	{ CCI_REG8(0x6593), 0x07 },
	{ CCI_REG8(0x6594), 0x05 },
	{ CCI_REG8(0x6595), 0x07 },
	{ CCI_REG8(0x6596), 0x05 },
	{ CCI_REG8(0x6597), 0x05 },
	{ CCI_REG8(0x6598), 0x05 },
	{ CCI_REG8(0x6599), 0x05 },
	{ CCI_REG8(0x659a), 0x05 },
	{ CCI_REG8(0x659b), 0x05 },
	{ CCI_REG8(0x659c), 0x05 },
	{ CCI_REG8(0x659d), 0x05 },
	{ CCI_REG8(0x659e), 0x07 },
	{ CCI_REG8(0x659f), 0x05 },
	{ CCI_REG8(0x65a0), 0x07 },
	{ CCI_REG8(0x65a1), 0x05 },
	{ CCI_REG8(0x65a2), 0x07 },
	{ CCI_REG8(0x65a3), 0x05 },
	{ CCI_REG8(0x65a4), 0x07 },
	{ CCI_REG8(0x65a5), 0x05 },
	{ CCI_REG8(0x65a6), 0x05 },
	{ CCI_REG8(0x65a7), 0x05 },
	{ CCI_REG8(0x65a8), 0x05 },
	{ CCI_REG8(0x65a9), 0x05 },
	{ CCI_REG8(0x65aa), 0x05 },
	{ CCI_REG8(0x65ab), 0x05 },
	{ CCI_REG8(0x65ac), 0x05 },
	{ CCI_REG8(0x65ad), 0x07 },
	{ CCI_REG8(0x65ae), 0x07 },
	{ CCI_REG8(0x65af), 0x07 },
	{ CCI_REG8(0x65b0), 0x05 },
	{ CCI_REG8(0x65b1), 0x05 },
	{ CCI_REG8(0x65b2), 0x05 },
	{ CCI_REG8(0x65b3), 0x05 },
	{ CCI_REG8(0x65b4), 0x07 },
	{ CCI_REG8(0x65b5), 0x07 },
	{ CCI_REG8(0x65b6), 0x07 },
	{ CCI_REG8(0x65b7), 0x07 },
	{ CCI_REG8(0x65b8), 0x05 },
	{ CCI_REG8(0x65b9), 0x05 },
	{ CCI_REG8(0x65ba), 0x05 },
	{ CCI_REG8(0x65bb), 0x05 },
	{ CCI_REG8(0x65bc), 0x05 },
	{ CCI_REG8(0x65bd), 0x05 },
	{ CCI_REG8(0x65be), 0x05 },
	{ CCI_REG8(0x65bf), 0x05 },
	{ CCI_REG8(0x65c0), 0x05 },
	{ CCI_REG8(0x65c1), 0x05 },
	{ CCI_REG8(0x65c2), 0x05 },
	{ CCI_REG8(0x65c3), 0x05 },
	{ CCI_REG8(0x65c4), 0x05 },
	{ CCI_REG8(0x65c5), 0x05 },
	{ CCI_REG8(0x6e1c), 0x00 },
	{ CCI_REG8(0x6e1d), 0x00 },
	{ CCI_REG8(0x6e25), 0x00 },
	{ CCI_REG8(0x6e38), 0x03 },
	{ CCI_REG8(0x895c), 0x01 },
	{ CCI_REG8(0x895d), 0x00 },
	{ CCI_REG8(0x8966), 0x00 },
	{ CCI_REG8(0x8967), 0x4e },
	{ CCI_REG8(0x896a), 0x00 },
	{ CCI_REG8(0x896b), 0x24 },
	{ CCI_REG8(0x896f), 0x34 },
	{ CCI_REG8(0x8976), 0x00 },
	{ CCI_REG8(0x8977), 0x00 },
	{ CCI_REG8(0x9004), 0x1f },
	{ CCI_REG8(0x9200), 0xb7 },
	{ CCI_REG8(0x9201), 0x34 },
	{ CCI_REG8(0x9202), 0xb7 },
	{ CCI_REG8(0x9203), 0x36 },
	{ CCI_REG8(0x9204), 0xb7 },
	{ CCI_REG8(0x9205), 0x37 },
	{ CCI_REG8(0x9206), 0xb7 },
	{ CCI_REG8(0x9207), 0x38 },
	{ CCI_REG8(0x9208), 0xb7 },
	{ CCI_REG8(0x9209), 0x39 },
	{ CCI_REG8(0x920a), 0xb7 },
	{ CCI_REG8(0x920b), 0x3a },
	{ CCI_REG8(0x920c), 0xb7 },
	{ CCI_REG8(0x920d), 0x3c },
	{ CCI_REG8(0x920e), 0xb7 },
	{ CCI_REG8(0x920f), 0x3d },
	{ CCI_REG8(0x9210), 0xb7 },
	{ CCI_REG8(0x9211), 0x3e },
	{ CCI_REG8(0x9212), 0xb7 },
	{ CCI_REG8(0x9213), 0x3f },
	{ CCI_REG8(0x9214), 0xf6 },
	{ CCI_REG8(0x9215), 0x13 },
	{ CCI_REG8(0x9216), 0xf6 },
	{ CCI_REG8(0x9217), 0x34 },
	{ CCI_REG8(0x9218), 0xf4 },
	{ CCI_REG8(0x9219), 0xa7 },
	{ CCI_REG8(0x921a), 0xf4 },
	{ CCI_REG8(0x921b), 0xaa },
	{ CCI_REG8(0x921c), 0xf4 },
	{ CCI_REG8(0x921d), 0xad },
	{ CCI_REG8(0x921e), 0xf4 },
	{ CCI_REG8(0x921f), 0xb0 },
	{ CCI_REG8(0x9220), 0xf4 },
	{ CCI_REG8(0x9221), 0xb3 },
	{ CCI_REG8(0x9222), 0x85 },
	{ CCI_REG8(0x9223), 0x77 },
	{ CCI_REG8(0x9224), 0xc4 },
	{ CCI_REG8(0x9225), 0x4b },
	{ CCI_REG8(0x9226), 0xc4 },
	{ CCI_REG8(0x9227), 0x4c },
	{ CCI_REG8(0x9228), 0xc4 },
	{ CCI_REG8(0x9229), 0x4d },
	{ CCI_REG8(0x922a), 0xf5 },
	{ CCI_REG8(0x922b), 0x5e },
	{ CCI_REG8(0x922c), 0xf5 },
	{ CCI_REG8(0x922d), 0x5f },
	{ CCI_REG8(0x922e), 0xf5 },
	{ CCI_REG8(0x922f), 0x64 },
	{ CCI_REG8(0x9230), 0xf5 },
	{ CCI_REG8(0x9231), 0x65 },
	{ CCI_REG8(0x9232), 0xf5 },
	{ CCI_REG8(0x9233), 0x6a },
	{ CCI_REG8(0x9234), 0xf5 },
	{ CCI_REG8(0x9235), 0x6b },
	{ CCI_REG8(0x9236), 0xf5 },
	{ CCI_REG8(0x9237), 0x70 },
	{ CCI_REG8(0x9238), 0xf5 },
	{ CCI_REG8(0x9239), 0x71 },
	{ CCI_REG8(0x923a), 0xf5 },
	{ CCI_REG8(0x923b), 0x76 },
	{ CCI_REG8(0x923c), 0xf5 },
	{ CCI_REG8(0x923d), 0x77 },
	{ CCI_REG8(0x9810), 0x14 },
	{ CCI_REG8(0x9814), 0x14 },
	{ CCI_REG8(0xc020), 0x00 },
	{ CCI_REG8(0xc026), 0x00 },
	{ CCI_REG8(0xc027), 0x00 },
	{ CCI_REG8(0xc448), 0x01 },
	{ CCI_REG8(0xc44f), 0x01 },
	{ CCI_REG8(0xc450), 0x00 },
	{ CCI_REG8(0xc451), 0x00 },
	{ CCI_REG8(0xc452), 0x01 },
	{ CCI_REG8(0xc455), 0x00 },
	{ CCI_REG8(0xe186), 0x36 },
	{ CCI_REG8(0xe206), 0x35 },
	{ CCI_REG8(0xe226), 0x33 },
	{ CCI_REG8(0xe266), 0x34 },
	{ CCI_REG8(0xe2a6), 0x31 },
	{ CCI_REG8(0xe2c6), 0x37 },
	{ CCI_REG8(0xe2e6), 0x32 },
	{ CCI_REG8(0x88d6), 0x60 },
	{ CCI_REG8(0x9852), 0x00 },
	{ CCI_REG8(0xa569), 0x06 },
	{ CCI_REG8(0xa56a), 0x13 },
	{ CCI_REG8(0xa56b), 0x13 },
	{ CCI_REG8(0xa56c), 0x01 },
	{ CCI_REG8(0xa678), 0x00 },
	{ CCI_REG8(0xa679), 0x20 },
	{ CCI_REG8(0xa812), 0x00 },
	{ CCI_REG8(0xa813), 0x3f },
	{ CCI_REG8(0xa814), 0x3f },
	{ CCI_REG8(0xa830), 0x68 },
	{ CCI_REG8(0xa831), 0x56 },
	{ CCI_REG8(0xa832), 0x2b },
	{ CCI_REG8(0xa833), 0x55 },
	{ CCI_REG8(0xa834), 0x55 },
	{ CCI_REG8(0xa835), 0x16 },
	{ CCI_REG8(0xa837), 0x51 },
	{ CCI_REG8(0xa838), 0x34 },
	{ CCI_REG8(0xa854), 0x4f },
	{ CCI_REG8(0xa855), 0x48 },
	{ CCI_REG8(0xa856), 0x45 },
	{ CCI_REG8(0xa857), 0x02 },
	{ CCI_REG8(0xa85a), 0x23 },
	{ CCI_REG8(0xa85b), 0x16 },
	{ CCI_REG8(0xa85c), 0x12 },
	{ CCI_REG8(0xa85d), 0x02 },
	{ CCI_REG8(0xaa55), 0x00 },
	{ CCI_REG8(0xaa56), 0x01 },
	{ CCI_REG8(0xaa57), 0x30 },
	{ CCI_REG8(0xaa58), 0x01 },
	{ CCI_REG8(0xaa59), 0x30 },
	{ CCI_REG8(0xac72), 0x01 },
	{ CCI_REG8(0xac73), 0x26 },
	{ CCI_REG8(0xac74), 0x01 },
	{ CCI_REG8(0xac75), 0x26 },
	{ CCI_REG8(0xac76), 0x00 },
	{ CCI_REG8(0xac77), 0xc4 },
	{ CCI_REG8(0xae09), 0xff },
	{ CCI_REG8(0xae0a), 0xff },
	{ CCI_REG8(0xae12), 0x58 },
	{ CCI_REG8(0xae13), 0x58 },
	{ CCI_REG8(0xae15), 0x10 },
	{ CCI_REG8(0xae16), 0x10 },
	{ CCI_REG8(0xaf05), 0x48 },
	{ CCI_REG8(0xb069), 0x02 },
	{ CCI_REG8(0xea4b), 0x00 },
	{ CCI_REG8(0xea4c), 0x00 },
	{ CCI_REG8(0xea4d), 0x00 },
	{ CCI_REG8(0xea4e), 0x00 },
	{ CCI_REG8(0x3130), 0x01 },
};

static const struct cci_reg_sequence imx615_mode_regs[] = {
	{ CCI_REG8(0x0112), 0x0a },
	{ CCI_REG8(0x0113), 0x0a },
	{ CCI_REG8(0x0114), 0x03 },
	{ CCI_REG8(0x0342), 0x0e },
	{ CCI_REG8(0x0343), 0xb8 },
	{ CCI_REG8(0x0340), 0x0a },
	{ CCI_REG8(0x0341), 0x08 },
	{ CCI_REG8(0x0344), 0x00 },
	{ CCI_REG8(0x0345), 0x00 },
	{ CCI_REG8(0x0346), 0x00 },
	{ CCI_REG8(0x0347), 0x00 },
	{ CCI_REG8(0x0348), 0x19 },
	{ CCI_REG8(0x0349), 0x9f },
	{ CCI_REG8(0x034a), 0x13 },
	{ CCI_REG8(0x034b), 0x3f },
	{ CCI_REG8(0x0900), 0x01 },
	{ CCI_REG8(0x0901), 0x22 },
	{ CCI_REG8(0x0902), 0x08 },
	{ CCI_REG8(0x3246), 0x81 },
	{ CCI_REG8(0x3247), 0x81 },
	{ CCI_REG8(0x0401), 0x00 },
	{ CCI_REG8(0x0404), 0x00 },
	{ CCI_REG8(0x0405), 0x10 },
	{ CCI_REG8(0x0408), 0x00 },
	{ CCI_REG8(0x0409), 0x00 },
	{ CCI_REG8(0x040a), 0x00 },
	{ CCI_REG8(0x040b), 0x00 },
	{ CCI_REG8(0x040c), 0x0c },
	{ CCI_REG8(0x040d), 0xd0 },
	{ CCI_REG8(0x040e), 0x09 },
	{ CCI_REG8(0x040f), 0xa0 },
	{ CCI_REG8(0x034c), 0x0c },
	{ CCI_REG8(0x034d), 0xd0 },
	{ CCI_REG8(0x034e), 0x09 },
	{ CCI_REG8(0x034f), 0xa0 },
	{ CCI_REG8(0x0301), 0x05 },
	{ CCI_REG8(0x0303), 0x04 },
	{ CCI_REG8(0x0305), 0x04 },
	{ CCI_REG8(0x0306), 0x00 },
	{ CCI_REG8(0x0307), 0xf2 },
	{ CCI_REG8(0x030b), 0x02 },
	{ CCI_REG8(0x030d), 0x0c },
	{ CCI_REG8(0x030e), 0x02 },
	{ CCI_REG8(0x030f), 0xae },
	{ CCI_REG8(0x0310), 0x01 },
	{ CCI_REG8(0x3620), 0x00 },
	{ CCI_REG8(0x3621), 0x00 },
	{ CCI_REG8(0x3c12), 0x56 },
	{ CCI_REG8(0x3c13), 0x52 },
	{ CCI_REG8(0x3c14), 0x3e },
	{ CCI_REG8(0x3f0c), 0x00 },
	{ CCI_REG8(0x3f14), 0x01 },
	{ CCI_REG8(0x3f80), 0x00 },
	{ CCI_REG8(0x3f81), 0xa0 },
	{ CCI_REG8(0x3f8c), 0x00 },
	{ CCI_REG8(0x3f8d), 0x00 },
	{ CCI_REG8(0x3ffc), 0x00 },
	{ CCI_REG8(0x3ffd), 0x1e },
	{ CCI_REG8(0x3ffe), 0x00 },
	{ CCI_REG8(0x3fff), 0xdc },
	{ CCI_REG8(0x0202), 0x09 },
	{ CCI_REG8(0x0203), 0xd8 },
	{ CCI_REG8(0x0204), 0x00 },
	{ CCI_REG8(0x0205), 0x70 },
	{ CCI_REG8(0x020e), 0x01 },
	{ CCI_REG8(0x020f), 0x00 },
	{ CCI_REG8(0x0210), 0x01 },
	{ CCI_REG8(0x0211), 0x00 },
	{ CCI_REG8(0x0212), 0x01 },
	{ CCI_REG8(0x0213), 0x00 },
	{ CCI_REG8(0x0214), 0x01 },
	{ CCI_REG8(0x0215), 0x00 },
};

static const s64 imx615_link_freqs[] = { IMX615_LINK_FREQ };

static const char * const imx615_supply_names[] = { "avdd", "dvdd", "dovdd" };

struct imx615 {
	struct v4l2_subdev sd;
	struct media_pad pad;
	struct device *dev;
	struct regmap *regmap;
	struct clk *mclk;
	struct gpio_desc *reset;
	struct regulator_bulk_data supplies[ARRAY_SIZE(imx615_supply_names)];
	struct v4l2_ctrl_handler ctrls;
	struct v4l2_ctrl *exposure;
};

static inline struct imx615 *to_imx615(struct v4l2_subdev *sd)
{
	return container_of(sd, struct imx615, sd);
}

static int imx615_power_on(struct device *dev)
{
	struct imx615 *s = to_imx615(dev_get_drvdata(dev));
	int i, ret;

	for (i = 0; i < ARRAY_SIZE(imx615_supply_names); i++) {
		ret = regulator_enable(s->supplies[i].consumer);
		if (ret)
			goto err_supplies;
		fsleep(2000);
	}

	ret = clk_prepare_enable(s->mclk);
	if (ret)
		goto err_supplies;
	fsleep(5000);

	gpiod_set_value_cansleep(s->reset, 0);
	fsleep(10000);

	return 0;

err_supplies:
	while (--i >= 0)
		regulator_disable(s->supplies[i].consumer);
	return ret;
}

static int imx615_power_off(struct device *dev)
{
	struct imx615 *s = to_imx615(dev_get_drvdata(dev));
	int i;

	gpiod_set_value_cansleep(s->reset, 1);
	clk_disable_unprepare(s->mclk);
	for (i = ARRAY_SIZE(imx615_supply_names) - 1; i >= 0; i--)
		regulator_disable(s->supplies[i].consumer);

	return 0;
}

static int imx615_set_ctrl(struct v4l2_ctrl *ctrl)
{
	struct imx615 *s = container_of(ctrl->handler, struct imx615, ctrls);
	int ret = 0;

	if (ctrl->id == V4L2_CID_VBLANK) {
		s64 max = IMX615_HEIGHT + ctrl->val - IMX615_EXPOSURE_MARGIN;

		ret = __v4l2_ctrl_modify_range(s->exposure,
					       IMX615_EXPOSURE_MIN, max, 1,
					       min_t(s64, max,
						     s->exposure->default_value));
		if (ret)
			return ret;
	}

	if (!pm_runtime_get_if_in_use(s->dev))
		return 0;

	cci_write(s->regmap, CCI_REG8(0x0104), 1, &ret);

	switch (ctrl->id) {
	case V4L2_CID_EXPOSURE:
		cci_write(s->regmap, CCI_REG16(0x0202), ctrl->val, &ret);
		break;
	case V4L2_CID_ANALOGUE_GAIN:
		cci_write(s->regmap, CCI_REG16(0x0204), ctrl->val, &ret);
		break;
	case V4L2_CID_VBLANK:
		cci_write(s->regmap, CCI_REG16(0x0340),
			  IMX615_HEIGHT + ctrl->val, &ret);
		break;
	default:
		break;
	}

	cci_write(s->regmap, CCI_REG8(0x0104), 0, &ret);

	pm_runtime_put(s->dev);

	return ret;
}

static const struct v4l2_ctrl_ops imx615_ctrl_ops = {
	.s_ctrl = imx615_set_ctrl,
};

static int imx615_set_streaming(struct imx615 *s, bool enable)
{
	int ret = 0;

	cci_write(s->regmap, CCI_REG8(0x0100), enable, &ret);

	return ret;
}

static int imx615_enable_streams(struct v4l2_subdev *sd,
				 struct v4l2_subdev_state *state,
				 u32 pad, u64 streams_mask)
{
	struct imx615 *s = to_imx615(sd);
	int ret;

	ret = pm_runtime_resume_and_get(s->dev);
	if (ret)
		return ret;

	cci_multi_reg_write(s->regmap, imx615_init_regs,
			    ARRAY_SIZE(imx615_init_regs), &ret);
	cci_multi_reg_write(s->regmap, imx615_mode_regs,
			    ARRAY_SIZE(imx615_mode_regs), &ret);
	if (!ret)
		ret = __v4l2_ctrl_handler_setup(&s->ctrls);
	if (!ret)
		ret = imx615_set_streaming(s, true);
	if (ret)
		pm_runtime_put(s->dev);

	return ret;
}

static int imx615_disable_streams(struct v4l2_subdev *sd,
				  struct v4l2_subdev_state *state,
				  u32 pad, u64 streams_mask)
{
	struct imx615 *s = to_imx615(sd);
	int ret = imx615_set_streaming(s, false);

	pm_runtime_put(s->dev);

	return ret;
}

static int imx615_enum_mbus_code(struct v4l2_subdev *sd,
			      struct v4l2_subdev_state *state,
			      struct v4l2_subdev_mbus_code_enum *code)
{
	if (code->index)
		return -EINVAL;

	code->code = MEDIA_BUS_FMT_SRGGB10_1X10;

	return 0;
}

static int imx615_enum_frame_size(struct v4l2_subdev *sd,
			       struct v4l2_subdev_state *state,
			       struct v4l2_subdev_frame_size_enum *fse)
{
	if (fse->index || fse->code != MEDIA_BUS_FMT_SRGGB10_1X10)
		return -EINVAL;

	fse->min_width = IMX615_WIDTH;
	fse->max_width = IMX615_WIDTH;
	fse->min_height = IMX615_HEIGHT;
	fse->max_height = IMX615_HEIGHT;

	return 0;
}

static int imx615_get_selection(struct v4l2_subdev *sd,
			     struct v4l2_subdev_state *state,
			     struct v4l2_subdev_selection *sel)
{
	switch (sel->target) {
	case V4L2_SEL_TGT_CROP:
	case V4L2_SEL_TGT_CROP_DEFAULT:
	case V4L2_SEL_TGT_CROP_BOUNDS:
	case V4L2_SEL_TGT_NATIVE_SIZE:
		sel->r.left = 0;
		sel->r.top = 0;
		sel->r.width = IMX615_WIDTH;
		sel->r.height = IMX615_HEIGHT;
		return 0;
	default:
		return -EINVAL;
	}
}

static int imx615_init_state(struct v4l2_subdev *sd,
			  struct v4l2_subdev_state *state)
{
	struct v4l2_mbus_framefmt *fmt = v4l2_subdev_state_get_format(state, 0);

	fmt->width = IMX615_WIDTH;
	fmt->height = IMX615_HEIGHT;
	fmt->code = MEDIA_BUS_FMT_SRGGB10_1X10;
	fmt->field = V4L2_FIELD_NONE;
	fmt->colorspace = V4L2_COLORSPACE_RAW;

	return 0;
}

static const struct v4l2_subdev_video_ops imx615_video_ops = {
	.s_stream = v4l2_subdev_s_stream_helper,
};

static const struct v4l2_subdev_pad_ops imx615_pad_ops = {
	.enum_mbus_code = imx615_enum_mbus_code,
	.enum_frame_size = imx615_enum_frame_size,
	.get_fmt = v4l2_subdev_get_fmt,
	.set_fmt = v4l2_subdev_get_fmt,
	.get_selection = imx615_get_selection,
	.enable_streams = imx615_enable_streams,
	.disable_streams = imx615_disable_streams,
};

static const struct v4l2_subdev_ops imx615_subdev_ops = {
	.video = &imx615_video_ops,
	.pad = &imx615_pad_ops,
};

static const struct v4l2_subdev_internal_ops imx615_internal_ops = {
	.init_state = imx615_init_state,
};

static int imx615_check_hwcfg(struct device *dev)
{
	struct v4l2_fwnode_endpoint ep = { .bus_type = V4L2_MBUS_CSI2_DPHY };
	struct fwnode_handle *fwnode;
	unsigned long bitmap;
	int ret;

	fwnode = fwnode_graph_get_next_endpoint(dev_fwnode(dev), NULL);
	if (!fwnode)
		return -EPROBE_DEFER;

	ret = v4l2_fwnode_endpoint_alloc_parse(fwnode, &ep);
	fwnode_handle_put(fwnode);
	if (ret)
		return ret;

	if (ep.bus.mipi_csi2.num_data_lanes != IMX615_DATA_LANES)
		ret = dev_err_probe(dev, -EINVAL, "need %u data lanes\n",
				    IMX615_DATA_LANES);
	else
		ret = v4l2_link_freq_to_bitmap(dev, ep.link_frequencies,
					       ep.nr_of_link_frequencies,
					       imx615_link_freqs,
					       ARRAY_SIZE(imx615_link_freqs),
					       &bitmap);

	v4l2_fwnode_endpoint_free(&ep);

	return ret;
}

static int imx615_init_controls(struct imx615 *s)
{
	struct v4l2_ctrl_handler *hdl = &s->ctrls;
	struct v4l2_fwnode_device_properties props;
	u32 vblank = IMX615_FRAME_LENGTH - IMX615_HEIGHT;
	u32 hblank = IMX615_LINE_LENGTH - IMX615_WIDTH;
	struct v4l2_ctrl *ctrl;
	int ret;

	v4l2_ctrl_handler_init(hdl, 8);

	ctrl = v4l2_ctrl_new_int_menu(hdl, &imx615_ctrl_ops, V4L2_CID_LINK_FREQ,
				      0, 0, imx615_link_freqs);
	if (ctrl)
		ctrl->flags |= V4L2_CTRL_FLAG_READ_ONLY;

	v4l2_ctrl_new_std(hdl, &imx615_ctrl_ops, V4L2_CID_PIXEL_RATE,
			  IMX615_PIXEL_RATE, IMX615_PIXEL_RATE, 1,
			  IMX615_PIXEL_RATE);

	ctrl = v4l2_ctrl_new_std(hdl, &imx615_ctrl_ops, V4L2_CID_HBLANK,
				 hblank, hblank, 1, hblank);
	if (ctrl)
		ctrl->flags |= V4L2_CTRL_FLAG_READ_ONLY;

	v4l2_ctrl_new_std(hdl, &imx615_ctrl_ops, V4L2_CID_VBLANK, vblank,
			  0xffff - IMX615_HEIGHT, 1, vblank);

	s->exposure = v4l2_ctrl_new_std(hdl, &imx615_ctrl_ops, V4L2_CID_EXPOSURE,
					IMX615_EXPOSURE_MIN,
					IMX615_FRAME_LENGTH - IMX615_EXPOSURE_MARGIN,
					1, IMX615_FRAME_LENGTH / 4);

	v4l2_ctrl_new_std(hdl, &imx615_ctrl_ops, V4L2_CID_ANALOGUE_GAIN,
			  IMX615_GAIN_MIN, IMX615_GAIN_MAX, IMX615_GAIN_STEP,
			  IMX615_GAIN_MIN);

	ret = v4l2_fwnode_device_parse(s->dev, &props);
	if (ret)
		return ret;

	v4l2_ctrl_new_fwnode_properties(hdl, &imx615_ctrl_ops, &props);

	s->sd.ctrl_handler = hdl;

	return hdl->error;
}

static int imx615_identify(struct imx615 *s)
{
	u64 val = 0;
	int ret = 0;

	cci_read(s->regmap, IMX615_REG_CHIP_ID, &val, &ret);
	if (ret)
		return dev_err_probe(s->dev, ret, "failed to read chip ID\n");

	if (val != IMX615_CHIP_ID)
		return dev_err_probe(s->dev, -ENODEV,
				     "unexpected chip ID 0x%llx\n", val);

	return 0;
}

static int imx615_probe(struct i2c_client *client)
{
	struct device *dev = &client->dev;
	const char *position;
	struct imx615 *s;
	int i, ret;

	s = devm_kzalloc(dev, sizeof(*s), GFP_KERNEL);
	if (!s)
		return -ENOMEM;

	s->dev = dev;

	ret = imx615_check_hwcfg(dev);
	if (ret)
		return ret;

	s->regmap = devm_cci_regmap_init_i2c(client, 16);
	if (IS_ERR(s->regmap))
		return PTR_ERR(s->regmap);

	s->mclk = devm_v4l2_sensor_clk_get(dev, NULL);
	if (IS_ERR(s->mclk))
		return dev_err_probe(dev, PTR_ERR(s->mclk),
				     "failed to get clock\n");

	if (clk_get_rate(s->mclk) != IMX615_MCLK_FREQ)
		return dev_err_probe(dev, -EINVAL, "unsupported clock rate\n");

	s->reset = devm_gpiod_get(dev, "reset", GPIOD_OUT_HIGH);
	if (IS_ERR(s->reset))
		return dev_err_probe(dev, PTR_ERR(s->reset),
				     "failed to get reset GPIO\n");

	for (i = 0; i < ARRAY_SIZE(imx615_supply_names); i++)
		s->supplies[i].supply = imx615_supply_names[i];

	ret = devm_regulator_bulk_get(dev, ARRAY_SIZE(imx615_supply_names),
				      s->supplies);
	if (ret)
		return dev_err_probe(dev, ret, "failed to get supplies\n");

	v4l2_i2c_subdev_init(&s->sd, client, &imx615_subdev_ops);
	if (!device_property_read_string(dev, "label", &position))
		snprintf(s->sd.name, sizeof(s->sd.name), "imx615-%s %d-%04x",
			 position, i2c_adapter_id(client->adapter), client->addr);

	ret = imx615_power_on(dev);
	if (ret)
		return ret;

	ret = imx615_identify(s);
	if (ret)
		goto err_power_off;

	ret = imx615_init_controls(s);
	if (ret)
		goto err_free_ctrls;

	s->sd.internal_ops = &imx615_internal_ops;
	s->sd.flags |= V4L2_SUBDEV_FL_HAS_DEVNODE;
	s->sd.entity.function = MEDIA_ENT_F_CAM_SENSOR;
	s->pad.flags = MEDIA_PAD_FL_SOURCE;

	ret = media_entity_pads_init(&s->sd.entity, 1, &s->pad);
	if (ret)
		goto err_free_ctrls;

	s->sd.state_lock = s->ctrls.lock;
	ret = v4l2_subdev_init_finalize(&s->sd);
	if (ret)
		goto err_entity_cleanup;

	pm_runtime_set_active(dev);
	pm_runtime_get_noresume(dev);
	pm_runtime_enable(dev);

	ret = v4l2_async_register_subdev_sensor(&s->sd);
	if (ret)
		goto err_pm_disable;

	pm_runtime_set_autosuspend_delay(dev, 1000);
	pm_runtime_use_autosuspend(dev);
	pm_runtime_put_autosuspend(dev);

	return 0;

err_pm_disable:
	pm_runtime_disable(dev);
	pm_runtime_put_noidle(dev);
	v4l2_subdev_cleanup(&s->sd);
err_entity_cleanup:
	media_entity_cleanup(&s->sd.entity);
err_free_ctrls:
	v4l2_ctrl_handler_free(&s->ctrls);
err_power_off:
	imx615_power_off(dev);

	return ret;
}

static void imx615_remove(struct i2c_client *client)
{
	struct imx615 *s = to_imx615(i2c_get_clientdata(client));

	v4l2_async_unregister_subdev(&s->sd);
	v4l2_subdev_cleanup(&s->sd);
	media_entity_cleanup(&s->sd.entity);
	v4l2_ctrl_handler_free(&s->ctrls);

	pm_runtime_disable(s->dev);
	if (!pm_runtime_status_suspended(s->dev))
		imx615_power_off(s->dev);
	pm_runtime_set_suspended(s->dev);
}

static DEFINE_RUNTIME_DEV_PM_OPS(imx615_pm_ops, imx615_power_off,
				 imx615_power_on, NULL);

static const struct of_device_id imx615_of_match[] = {
	{ .compatible = "sony,imx615" },
	{ }
};
MODULE_DEVICE_TABLE(of, imx615_of_match);

static struct i2c_driver imx615_i2c_driver = {
	.driver = {
		.name = "imx615",
		.of_match_table = imx615_of_match,
		.pm = pm_ptr(&imx615_pm_ops),
	},
	.probe = imx615_probe,
	.remove = imx615_remove,
};
module_i2c_driver(imx615_i2c_driver);

MODULE_DESCRIPTION("Sony IMX615 camera sensor driver");
MODULE_LICENSE("GPL");
