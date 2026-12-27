// SPDX-License-Identifier: GPL-2.0
/*
 * V4L2 sensor driver for the OmniVision OV02B10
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

#define OV02B10_MCLK_FREQ		24000000
#define OV02B10_LINK_FREQ		330000000
#define OV02B10_PIXEL_RATE		66000000
#define OV02B10_DATA_LANES		1

#define OV02B10_WIDTH		1600
#define OV02B10_HEIGHT		1200
#define OV02B10_LINE_LENGTH	1792
#define OV02B10_FRAME_LENGTH	1221

#define OV02B10_REG_CHIP_ID	CCI_REG16(0x02)
#define OV02B10_CHIP_ID		0x002b

#define OV02B10_EXPOSURE_MIN	4
#define OV02B10_EXPOSURE_MARGIN	8
#define OV02B10_GAIN_MIN		0x10
#define OV02B10_GAIN_MAX		0xf8
#define OV02B10_GAIN_STEP		1

static const struct cci_reg_sequence ov02b10_reset_regs[] = {
	{ CCI_REG8(0xfc), 0x01 },
};

static const struct cci_reg_sequence ov02b10_init_regs[] = {
	{ CCI_REG8(0xfd), 0x00 },
	{ CCI_REG8(0xfd), 0x00 },
	{ CCI_REG8(0x24), 0x02 },
	{ CCI_REG8(0x25), 0x06 },
	{ CCI_REG8(0x29), 0x03 },
	{ CCI_REG8(0x2a), 0x34 },
	{ CCI_REG8(0x1e), 0x17 },
	{ CCI_REG8(0x33), 0x07 },
	{ CCI_REG8(0x35), 0x07 },
	{ CCI_REG8(0x4a), 0x0c },
	{ CCI_REG8(0x3a), 0x05 },
	{ CCI_REG8(0x3b), 0x02 },
	{ CCI_REG8(0x3e), 0x00 },
	{ CCI_REG8(0x46), 0x01 },
	{ CCI_REG8(0x6d), 0x03 },
	{ CCI_REG8(0xfd), 0x01 },
	{ CCI_REG8(0x0e), 0x02 },
	{ CCI_REG8(0x0f), 0x1a },
	{ CCI_REG8(0x18), 0x00 },
	{ CCI_REG8(0x22), 0xff },
	{ CCI_REG8(0x23), 0x02 },
	{ CCI_REG8(0x17), 0x2c },
	{ CCI_REG8(0x19), 0x20 },
	{ CCI_REG8(0x1b), 0x06 },
	{ CCI_REG8(0x1c), 0x04 },
	{ CCI_REG8(0x20), 0x03 },
	{ CCI_REG8(0x30), 0x01 },
	{ CCI_REG8(0x33), 0x01 },
	{ CCI_REG8(0x31), 0x0a },
	{ CCI_REG8(0x32), 0x09 },
	{ CCI_REG8(0x38), 0x01 },
	{ CCI_REG8(0x39), 0x01 },
	{ CCI_REG8(0x3a), 0x01 },
	{ CCI_REG8(0x3b), 0x01 },
	{ CCI_REG8(0x4f), 0x04 },
	{ CCI_REG8(0x4e), 0x05 },
	{ CCI_REG8(0x50), 0x01 },
	{ CCI_REG8(0x35), 0x0c },
	{ CCI_REG8(0x45), 0x2a },
	{ CCI_REG8(0x46), 0x2a },
	{ CCI_REG8(0x47), 0x2a },
	{ CCI_REG8(0x48), 0x2a },
	{ CCI_REG8(0x4a), 0x2c },
	{ CCI_REG8(0x4b), 0x2c },
	{ CCI_REG8(0x4c), 0x2c },
	{ CCI_REG8(0x4d), 0x2c },
	{ CCI_REG8(0x56), 0x3a },
	{ CCI_REG8(0x57), 0x0a },
	{ CCI_REG8(0x58), 0x24 },
	{ CCI_REG8(0x59), 0x20 },
	{ CCI_REG8(0x5a), 0x0a },
	{ CCI_REG8(0x5b), 0xff },
	{ CCI_REG8(0x37), 0x0a },
	{ CCI_REG8(0x42), 0x0e },
	{ CCI_REG8(0x68), 0x90 },
	{ CCI_REG8(0x69), 0xcd },
	{ CCI_REG8(0x6a), 0x8f },
	{ CCI_REG8(0x7c), 0x0a },
	{ CCI_REG8(0x7d), 0x0a },
	{ CCI_REG8(0x7e), 0x0a },
	{ CCI_REG8(0x7f), 0x08 },
	{ CCI_REG8(0x83), 0x14 },
	{ CCI_REG8(0x84), 0x14 },
	{ CCI_REG8(0x86), 0x14 },
	{ CCI_REG8(0x87), 0x07 },
	{ CCI_REG8(0x88), 0x0f },
	{ CCI_REG8(0x94), 0x02 },
	{ CCI_REG8(0x98), 0xd3 },
	{ CCI_REG8(0xfe), 0x02 },
	{ CCI_REG8(0xfd), 0x03 },
	{ CCI_REG8(0x97), 0x6c },
	{ CCI_REG8(0x98), 0x60 },
	{ CCI_REG8(0x99), 0x60 },
	{ CCI_REG8(0x9a), 0x6c },
	{ CCI_REG8(0xa1), 0x40 },
	{ CCI_REG8(0xb1), 0x40 },
	{ CCI_REG8(0xaf), 0x04 },
	{ CCI_REG8(0xae), 0x0d },
	{ CCI_REG8(0x88), 0x5b },
	{ CCI_REG8(0x89), 0x7c },
	{ CCI_REG8(0xb4), 0x05 },
	{ CCI_REG8(0x8c), 0x40 },
	{ CCI_REG8(0x8e), 0x40 },
	{ CCI_REG8(0x90), 0x40 },
	{ CCI_REG8(0x92), 0x40 },
	{ CCI_REG8(0x9b), 0x46 },
	{ CCI_REG8(0xac), 0x40 },
	{ CCI_REG8(0xfd), 0x00 },
	{ CCI_REG8(0x5a), 0x15 },
	{ CCI_REG8(0x74), 0x01 },
	{ CCI_REG8(0xfd), 0x00 },
	{ CCI_REG8(0x50), 0x40 },
	{ CCI_REG8(0x52), 0xb0 },
	{ CCI_REG8(0xfd), 0x01 },
	{ CCI_REG8(0x03), 0x70 },
	{ CCI_REG8(0x05), 0x10 },
	{ CCI_REG8(0x07), 0x20 },
	{ CCI_REG8(0x09), 0xb0 },
	{ CCI_REG8(0xfd), 0x03 },
	{ CCI_REG8(0xfb), 0x01 },
};

static const struct cci_reg_sequence ov02b10_mode_regs[] = {
	{ CCI_REG8(0xfd), 0x03 },
};

static const s64 ov02b10_link_freqs[] = { OV02B10_LINK_FREQ };

static const char * const ov02b10_supply_names[] = { "avdd", "dovdd" };

struct ov02b10 {
	struct v4l2_subdev sd;
	struct media_pad pad;
	struct device *dev;
	struct regmap *regmap;
	struct clk *mclk;
	struct gpio_desc *reset;
	struct regulator_bulk_data supplies[ARRAY_SIZE(ov02b10_supply_names)];
	struct v4l2_ctrl_handler ctrls;
	struct v4l2_ctrl *exposure;
};

static inline struct ov02b10 *to_ov02b10(struct v4l2_subdev *sd)
{
	return container_of(sd, struct ov02b10, sd);
}

static int ov02b10_power_on(struct device *dev)
{
	struct ov02b10 *s = to_ov02b10(dev_get_drvdata(dev));
	int i, ret;

	for (i = 0; i < ARRAY_SIZE(ov02b10_supply_names); i++) {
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

static int ov02b10_power_off(struct device *dev)
{
	struct ov02b10 *s = to_ov02b10(dev_get_drvdata(dev));
	int i;

	gpiod_set_value_cansleep(s->reset, 1);
	clk_disable_unprepare(s->mclk);
	for (i = ARRAY_SIZE(ov02b10_supply_names) - 1; i >= 0; i--)
		regulator_disable(s->supplies[i].consumer);

	return 0;
}

static int ov02b10_set_ctrl(struct v4l2_ctrl *ctrl)
{
	struct ov02b10 *s = container_of(ctrl->handler, struct ov02b10, ctrls);
	int ret = 0;

	if (ctrl->id == V4L2_CID_VBLANK) {
		s64 max = OV02B10_HEIGHT + ctrl->val - OV02B10_EXPOSURE_MARGIN;

		ret = __v4l2_ctrl_modify_range(s->exposure,
					       OV02B10_EXPOSURE_MIN, max, 1,
					       min_t(s64, max,
						     s->exposure->default_value));
		if (ret)
			return ret;
	}

	if (!pm_runtime_get_if_in_use(s->dev))
		return 0;

	if (!ret)
		cci_write(s->regmap, CCI_REG8(0xfd), 0x01, &ret);

	switch (ctrl->id) {
	case V4L2_CID_EXPOSURE:
		cci_write(s->regmap, CCI_REG16(0x0e), ctrl->val, &ret);
		break;
	case V4L2_CID_ANALOGUE_GAIN:
		cci_write(s->regmap, CCI_REG8(0x22), ctrl->val, &ret);
		break;
	default:
		break;
	}

	cci_write(s->regmap, CCI_REG8(0xfe), 0x02, &ret);

	pm_runtime_put(s->dev);

	return ret;
}

static const struct v4l2_ctrl_ops ov02b10_ctrl_ops = {
	.s_ctrl = ov02b10_set_ctrl,
};

static int ov02b10_set_streaming(struct ov02b10 *s, bool enable)
{
	int ret = 0;

	cci_write(s->regmap, CCI_REG8(0xfd), 0x03, &ret);
	cci_write(s->regmap, CCI_REG8(0xc2), enable, &ret);

	return ret;
}

static int ov02b10_enable_streams(struct v4l2_subdev *sd,
				  struct v4l2_subdev_state *state,
				  u32 pad, u64 streams_mask)
{
	struct ov02b10 *s = to_ov02b10(sd);
	int ret;

	ret = pm_runtime_resume_and_get(s->dev);
	if (ret)
		return ret;

	cci_multi_reg_write(s->regmap, ov02b10_reset_regs,
			    ARRAY_SIZE(ov02b10_reset_regs), &ret);
	fsleep(5000);
	cci_multi_reg_write(s->regmap, ov02b10_init_regs,
			    ARRAY_SIZE(ov02b10_init_regs), &ret);
	cci_multi_reg_write(s->regmap, ov02b10_mode_regs,
			    ARRAY_SIZE(ov02b10_mode_regs), &ret);
	if (!ret)
		ret = __v4l2_ctrl_handler_setup(&s->ctrls);
	if (!ret)
		ret = ov02b10_set_streaming(s, true);
	if (ret)
		pm_runtime_put(s->dev);

	return ret;
}

static int ov02b10_disable_streams(struct v4l2_subdev *sd,
				   struct v4l2_subdev_state *state,
				   u32 pad, u64 streams_mask)
{
	struct ov02b10 *s = to_ov02b10(sd);
	int ret = ov02b10_set_streaming(s, false);

	pm_runtime_put(s->dev);

	return ret;
}

static int ov02b10_enum_mbus_code(struct v4l2_subdev *sd,
			      struct v4l2_subdev_state *state,
			      struct v4l2_subdev_mbus_code_enum *code)
{
	if (code->index)
		return -EINVAL;

	code->code = MEDIA_BUS_FMT_SBGGR10_1X10;

	return 0;
}

static int ov02b10_enum_frame_size(struct v4l2_subdev *sd,
			       struct v4l2_subdev_state *state,
			       struct v4l2_subdev_frame_size_enum *fse)
{
	if (fse->index || fse->code != MEDIA_BUS_FMT_SBGGR10_1X10)
		return -EINVAL;

	fse->min_width = OV02B10_WIDTH;
	fse->max_width = OV02B10_WIDTH;
	fse->min_height = OV02B10_HEIGHT;
	fse->max_height = OV02B10_HEIGHT;

	return 0;
}

static int ov02b10_get_selection(struct v4l2_subdev *sd,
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
		sel->r.width = OV02B10_WIDTH;
		sel->r.height = OV02B10_HEIGHT;
		return 0;
	default:
		return -EINVAL;
	}
}

static int ov02b10_init_state(struct v4l2_subdev *sd,
			  struct v4l2_subdev_state *state)
{
	struct v4l2_mbus_framefmt *fmt = v4l2_subdev_state_get_format(state, 0);

	fmt->width = OV02B10_WIDTH;
	fmt->height = OV02B10_HEIGHT;
	fmt->code = MEDIA_BUS_FMT_SBGGR10_1X10;
	fmt->field = V4L2_FIELD_NONE;
	fmt->colorspace = V4L2_COLORSPACE_RAW;

	return 0;
}

static const struct v4l2_subdev_video_ops ov02b10_video_ops = {
	.s_stream = v4l2_subdev_s_stream_helper,
};

static const struct v4l2_subdev_pad_ops ov02b10_pad_ops = {
	.enum_mbus_code = ov02b10_enum_mbus_code,
	.enum_frame_size = ov02b10_enum_frame_size,
	.get_fmt = v4l2_subdev_get_fmt,
	.set_fmt = v4l2_subdev_get_fmt,
	.get_selection = ov02b10_get_selection,
	.enable_streams = ov02b10_enable_streams,
	.disable_streams = ov02b10_disable_streams,
};

static const struct v4l2_subdev_ops ov02b10_subdev_ops = {
	.video = &ov02b10_video_ops,
	.pad = &ov02b10_pad_ops,
};

static const struct v4l2_subdev_internal_ops ov02b10_internal_ops = {
	.init_state = ov02b10_init_state,
};

static int ov02b10_check_hwcfg(struct device *dev)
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

	if (ep.bus.mipi_csi2.num_data_lanes != OV02B10_DATA_LANES)
		ret = dev_err_probe(dev, -EINVAL, "need %u data lanes\n",
				    OV02B10_DATA_LANES);
	else
		ret = v4l2_link_freq_to_bitmap(dev, ep.link_frequencies,
					       ep.nr_of_link_frequencies,
					       ov02b10_link_freqs,
					       ARRAY_SIZE(ov02b10_link_freqs),
					       &bitmap);

	v4l2_fwnode_endpoint_free(&ep);

	return ret;
}

static int ov02b10_init_controls(struct ov02b10 *s)
{
	struct v4l2_ctrl_handler *hdl = &s->ctrls;
	struct v4l2_fwnode_device_properties props;
	u32 vblank = OV02B10_FRAME_LENGTH - OV02B10_HEIGHT;
	u32 hblank = OV02B10_LINE_LENGTH - OV02B10_WIDTH;
	struct v4l2_ctrl *ctrl;
	int ret;

	v4l2_ctrl_handler_init(hdl, 8);

	ctrl = v4l2_ctrl_new_int_menu(hdl, &ov02b10_ctrl_ops, V4L2_CID_LINK_FREQ,
				      0, 0, ov02b10_link_freqs);
	if (ctrl)
		ctrl->flags |= V4L2_CTRL_FLAG_READ_ONLY;

	v4l2_ctrl_new_std(hdl, &ov02b10_ctrl_ops, V4L2_CID_PIXEL_RATE,
			  OV02B10_PIXEL_RATE, OV02B10_PIXEL_RATE, 1,
			  OV02B10_PIXEL_RATE);

	ctrl = v4l2_ctrl_new_std(hdl, &ov02b10_ctrl_ops, V4L2_CID_HBLANK,
				 hblank, hblank, 1, hblank);
	if (ctrl)
		ctrl->flags |= V4L2_CTRL_FLAG_READ_ONLY;

	v4l2_ctrl_new_std(hdl, &ov02b10_ctrl_ops, V4L2_CID_VBLANK, vblank,
			  vblank, 1, vblank);

	s->exposure = v4l2_ctrl_new_std(hdl, &ov02b10_ctrl_ops, V4L2_CID_EXPOSURE,
					OV02B10_EXPOSURE_MIN,
					OV02B10_FRAME_LENGTH - OV02B10_EXPOSURE_MARGIN,
					1, OV02B10_FRAME_LENGTH / 4);

	v4l2_ctrl_new_std(hdl, &ov02b10_ctrl_ops, V4L2_CID_ANALOGUE_GAIN,
			  OV02B10_GAIN_MIN, OV02B10_GAIN_MAX, OV02B10_GAIN_STEP,
			  OV02B10_GAIN_MIN);

	ret = v4l2_fwnode_device_parse(s->dev, &props);
	if (ret)
		return ret;

	v4l2_ctrl_new_fwnode_properties(hdl, &ov02b10_ctrl_ops, &props);

	s->sd.ctrl_handler = hdl;

	return hdl->error;
}

static int ov02b10_identify(struct ov02b10 *s)
{
	u64 val = 0;
	int ret = 0;

	cci_write(s->regmap, CCI_REG8(0xfd), 0x00, &ret);
	cci_read(s->regmap, OV02B10_REG_CHIP_ID, &val, &ret);
	if (ret)
		return dev_err_probe(s->dev, ret, "failed to read chip ID\n");

	if (val != OV02B10_CHIP_ID)
		return dev_err_probe(s->dev, -ENODEV,
				     "unexpected chip ID 0x%llx\n", val);

	return 0;
}

static int ov02b10_probe(struct i2c_client *client)
{
	struct device *dev = &client->dev;
	const char *position;
	struct ov02b10 *s;
	int i, ret;

	s = devm_kzalloc(dev, sizeof(*s), GFP_KERNEL);
	if (!s)
		return -ENOMEM;

	s->dev = dev;

	ret = ov02b10_check_hwcfg(dev);
	if (ret)
		return ret;

	s->regmap = devm_cci_regmap_init_i2c(client, 8);
	if (IS_ERR(s->regmap))
		return PTR_ERR(s->regmap);

	s->mclk = devm_v4l2_sensor_clk_get(dev, NULL);
	if (IS_ERR(s->mclk))
		return dev_err_probe(dev, PTR_ERR(s->mclk),
				     "failed to get clock\n");

	if (clk_get_rate(s->mclk) != OV02B10_MCLK_FREQ)
		return dev_err_probe(dev, -EINVAL, "unsupported clock rate\n");

	s->reset = devm_gpiod_get(dev, "reset", GPIOD_OUT_HIGH);
	if (IS_ERR(s->reset))
		return dev_err_probe(dev, PTR_ERR(s->reset),
				     "failed to get reset GPIO\n");

	for (i = 0; i < ARRAY_SIZE(ov02b10_supply_names); i++)
		s->supplies[i].supply = ov02b10_supply_names[i];

	ret = devm_regulator_bulk_get(dev, ARRAY_SIZE(ov02b10_supply_names),
				      s->supplies);
	if (ret)
		return dev_err_probe(dev, ret, "failed to get supplies\n");

	v4l2_i2c_subdev_init(&s->sd, client, &ov02b10_subdev_ops);
	if (!device_property_read_string(dev, "label", &position))
		snprintf(s->sd.name, sizeof(s->sd.name), "ov02b10-%s %d-%04x",
			 position, i2c_adapter_id(client->adapter), client->addr);

	ret = ov02b10_power_on(dev);
	if (ret)
		return ret;

	ret = ov02b10_identify(s);
	if (ret)
		goto err_power_off;

	ret = ov02b10_init_controls(s);
	if (ret)
		goto err_free_ctrls;

	s->sd.internal_ops = &ov02b10_internal_ops;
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
	ov02b10_power_off(dev);

	return ret;
}

static void ov02b10_remove(struct i2c_client *client)
{
	struct ov02b10 *s = to_ov02b10(i2c_get_clientdata(client));

	v4l2_async_unregister_subdev(&s->sd);
	v4l2_subdev_cleanup(&s->sd);
	media_entity_cleanup(&s->sd.entity);
	v4l2_ctrl_handler_free(&s->ctrls);

	pm_runtime_disable(s->dev);
	if (!pm_runtime_status_suspended(s->dev))
		ov02b10_power_off(s->dev);
	pm_runtime_set_suspended(s->dev);
}

static DEFINE_RUNTIME_DEV_PM_OPS(ov02b10_pm_ops, ov02b10_power_off,
				 ov02b10_power_on, NULL);

static const struct of_device_id ov02b10_of_match[] = {
	{ .compatible = "ovti,ov02b10" },
	{ }
};
MODULE_DEVICE_TABLE(of, ov02b10_of_match);

static struct i2c_driver ov02b10_i2c_driver = {
	.driver = {
		.name = "ov02b10",
		.of_match_table = ov02b10_of_match,
		.pm = pm_ptr(&ov02b10_pm_ops),
	},
	.probe = ov02b10_probe,
	.remove = ov02b10_remove,
};
module_i2c_driver(ov02b10_i2c_driver);

MODULE_DESCRIPTION("OmniVision OV02B10 camera sensor driver");
MODULE_LICENSE("GPL");
