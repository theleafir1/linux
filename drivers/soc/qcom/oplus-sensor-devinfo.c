// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2018-2020 Oplus. All rights reserved.
 *
 * The OPLUS sensor DSP firmware reads the fitted sensor chips, their mounting
 * direction and tuning parameters from SMEM item 130. The downstream kernel
 * fills the item from the device tree; this is a trimmed port of
 * drivers/soc/oplus/sensor/oplus_sensor_devinfo.c.
 */
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/soc/qcom/smem.h>

#define CLOSE_PD  1
#define SENSOR_DEVINFO_DEBUG(a, arg...) pr_debug(a, ##arg)
#define SMEM_SENSOR 130

#define REG_NUM 10
#define PARAMETER_NUM 25
#define FEATURE_NUM 10
#define SOURCE_NUM 3
#define ALGO_PARAMETER_NUM 15
#define ALGO_FEATURE_NUM  5
#define DEFAULT_CONFIG 0xff

enum sensor_id {
    OPLUS_ACCEL,
    OPLUS_GYRO,
    OPLUS_MAG,
    OPLUS_LIGHT,
    OPLUS_PROXIMITY,
    OPLUS_SAR,
    OPLUS_CCT,
    OPLUS_CCT_REAR,
    OPLUS_BAROMETER,
    OPLUS_SARS,
    OPLUS_LIGHT_REAR,
    SENSORS_NUM
};

enum sensor_algo_id {
    OPLUS_PICKUP_DETECT,
    OPLUS_LUX_AOD,
    OPLUS_TP_GESTURE,
    OPLUS_FP_DISPLAY,
    OPLUS_FREE_FALL,
    OPLUS_CAMERA_PROTECT,
    OPLUS_MAG_FUSION,
    OPLUS_MEASUREMENT,
    SENSOR_ALGO_NUM
};

enum  {
    STK3A5X = 0x01,
    TCS3701 = 0x02,
    TCS3408 = 0x04,
    STK3A6X = 0x08,
    MN78911 = 0x10,
};

enum {
    LSM6DSM = 0x01,
    BMI160 = 0x02,
    LSM6DS3_C = 0x04,
    BMI260 = 0x08,
    LSM6DSO = 0x10,
    ICM4X6XX = 0x20,
    ICM4X607 = 0x40,
};

enum {
    AKM09918 = 0x01,
    MMC5603 = 0x02,
    MXG4300 = 0X04,
};

enum {
    LPS22HH = 0x01,
    BMP380 = 0x02,
};

enum {
    SX9324 = 0x01,
};

enum {
    CCT_TCS3408 = 0x01,
    CCT_STK37600 = 0x02
};

enum {
    TSL2540 = 0x01,
};

struct sensor_feature {
    int reg[REG_NUM];
    int parameter[PARAMETER_NUM];
    int feature[FEATURE_NUM];
};

struct sensor_hw {
    uint8_t sensor_name;
    uint8_t bus_number;
    uint8_t direction;
    uint8_t irq_number;
    struct sensor_feature feature;
};

struct sensor_vector {
    int sensor_id;
    struct sensor_hw hw[SOURCE_NUM];
};


struct sensor_algorithm {
    int sensor_id;
    int parameter[ALGO_PARAMETER_NUM];
    int feature[ALGO_FEATURE_NUM];
};

struct sensor_info {
    int magic_num;
    struct sensor_vector s_vector[SENSORS_NUM];
    struct sensor_algorithm a_vector[SENSOR_ALGO_NUM];
};

static const char * const als_feature[] = {
    "als-type",
    "is-unit-device",
    "is-als-dri",
    "als-factor",
    "is_als_initialed",
    "als_buffer_length"
};

static const char * const als_rear_feature[] = {
    "als-factor",
};

static void normalization_value(struct sensor_hw* hw, struct device_node *ch_node)
{
    int rc = 0;
    int value = 0;
    hw->feature.feature[6] = 1057;
    rc = of_property_read_u32(ch_node, "normalization_value", &value);
    if (!rc) {
        hw->feature.feature[6] = value;
        SENSOR_DEVINFO_DEBUG("normalization_value : %d\n", hw->feature.feature[6]);
    } else {
        pr_info("use default normalization parameters!\n");
    }
}
static void is_need_close_pd(struct sensor_hw* hw, struct device_node *ch_node)
{
    int rc = 0;
    int value = 0;
    hw->feature.feature[2] = 0;
    rc = of_property_read_u32(ch_node, "is_need_close_pd", &value);

    if (!rc) {
        if (CLOSE_PD == value) {
            hw->feature.feature[2] = CLOSE_PD;
        }
    }

}

static void parse_physical_sensor_common_dts(struct sensor_hw* hw, struct device_node *ch_node)
{
    int rc = 0;
    uint32_t chip_value = 0;
    rc = of_property_read_u32(ch_node, "sensor-name", &chip_value);

    if (rc) {
        hw->sensor_name = 0;
    } else {
        hw->sensor_name = chip_value;
    }

    rc = of_property_read_u32(ch_node, "bus-number", &chip_value);

    if (rc) {
        hw->bus_number = DEFAULT_CONFIG;//read from registry
    } else {
        hw->bus_number = chip_value;
    }

    rc = of_property_read_u32(ch_node, "sensor-direction", &chip_value);

    if (rc) {
        hw->direction = DEFAULT_CONFIG;//read from registry
    } else {
        hw->direction = chip_value;
    }

    rc = of_property_read_u32(ch_node, "irq-number", &chip_value);

    if (rc) {
        hw->irq_number = DEFAULT_CONFIG;//read from registry
    } else {
        hw->irq_number = chip_value;
    }

}

static void parse_magnetic_sensor_dts(struct sensor_hw* hw, struct device_node *ch_node)
{
    int value = 0;
    int rc = 0;
    int di = 0;
    int soft_default_para[18] = {10000, 0, 0, 0, 0, 0, 0, 0, 10000, 0, 0, 0, 0, 0, 0, 0, 10000, 0};
    //set default defaut mag
    memcpy((void *)&hw->feature.parameter[0], (void *)&soft_default_para[0], sizeof(soft_default_para));
    rc = of_property_read_u32(ch_node, "parameter-number", &value);
    if (!rc && value > 0 && value < PARAMETER_NUM) {
        rc = of_property_read_u32_array(ch_node,
                "soft-mag-parameter", &hw->feature.parameter[0], value);
        for (di = 0; di < value; di++) {
            SENSOR_DEVINFO_DEBUG("soft magnetic parameter[%d] : %d\n", di,
                hw->feature.parameter[di]);
            }
        return;
    } else {
        pr_info("parse soft magnetic parameter failed!\n");
    }
}

static void parse_proximity_sensor_dts(struct sensor_hw* hw, struct device_node *ch_node)
{
    int value = 0;
    int rc = 0;
    int di = 0;
    char *param[] = {
        "low_step",
        "high_step",
        "low_limit",
        "high_limit",
        "dirty_low_step",
        "dirty_high_step",
        "ps_dirty_limit",
        "ps_ir_limit",
        "ps_adjust_min",
        "ps_adjust_max",
        "sampling_count",
        "step_max",
        "step_min",
        "step_div",
        "anti_shake_delta",
        "dynamic_cali_max",
        "raw2offset_radio",
        "offset_max",
        "offset_range_min",
        "offset_range_max",
        "force_cali_limit",
        "cali_jitter_limit",
        "cal_offset_margin",
    };
    rc = of_property_read_u32(ch_node, "ps-type", &value);

    if (!rc) {
        hw->feature.feature[0] = value;
    }

    rc = of_property_read_u32(ch_node, "ps_saturation", &value);

    if (!rc) {
        hw->feature.feature[1] = value;
    }

    is_need_close_pd(hw, ch_node);
    rc = of_property_read_u32(ch_node, "ps_factory_cali_max", &value);

    if (!rc) {
        hw->feature.feature[3] = value;
    }

    for (di = 0; di < ARRAY_SIZE(param); di++) {
        rc = of_property_read_u32(ch_node, param[di], &value);

        if (!rc) {
            hw->feature.parameter[di] = value;
        }

        SENSOR_DEVINFO_DEBUG("parameter[%d] : %d\n", di, hw->feature.parameter[di]);
    }

    rc = of_property_read_u32(ch_node, "parameter-number", &value);

    if (!rc && value > 0 && value < REG_NUM - 1) {
        hw->feature.reg[0] = value;
        rc = of_property_read_u32_array(ch_node,
                "sensor-reg", &hw->feature.reg[1], value);

        for (di = 0; di < value / 2; di++) {
            SENSOR_DEVINFO_DEBUG("sensor reg 0x%x = 0x%x\n", hw->feature.reg[di * 2 + 1],
                hw->feature.reg[2 * di + 2]);
        }
    } else {
        pr_info("parse alsps sensor reg failed\n");
    }

    SENSOR_DEVINFO_DEBUG("ps-type:%d ps_saturation:%d is_need_close_pd:%d\n",
        hw->feature.feature[0], hw->feature.feature[1], hw->feature.feature[2]);
}

static void parse_light_sensor_dts(struct sensor_hw* hw, struct device_node *ch_node)
{
    int rc = 0;
    int value = 0;
    int di = 0;

    for (di = 0; di < ARRAY_SIZE(als_feature); di++) {
        rc = of_property_read_u32(ch_node, als_feature[di], &value);

        if (!rc) {
            hw->feature.feature[di] = value;
        } else {
            pr_info("parse %s failed!", als_feature[di]);
        }

        SENSOR_DEVINFO_DEBUG("feature[%d] : %d\n", di, hw->feature.feature[di]);
    }
    normalization_value(hw, ch_node);
}

static void parse_light_rear_sensor_dts(struct sensor_hw* hw, struct device_node *ch_node)
{
    int rc = 0;
    int value = 0;
    int di = 0;

    for (di = 0; di < ARRAY_SIZE(als_rear_feature); di++) {
        rc = of_property_read_u32(ch_node, als_rear_feature[di], &value);

        if (!rc) {
            hw->feature.feature[di] = value;
        } else {
            pr_info("parse %s failed!", als_rear_feature[di]);
        }

        SENSOR_DEVINFO_DEBUG("parse_light_rear_sensor_dts-feature[%d] : %d\n", di, hw->feature.feature[di]);
    }
}

static void parse_sar_sensor_dts(struct sensor_hw* hw, struct device_node *ch_node)
{
    int di = 0;
    int rc = 0;
    int value = 0;
    rc = of_property_read_u32(ch_node, "parameter-number", &value);

    if (!rc && value > 0 && value < PARAMETER_NUM) {
        rc = of_property_read_u32_array(ch_node,
                "sensor-reg", &hw->feature.parameter[0], value);

        for (di = 0; di < value / 2; di++) {
            SENSOR_DEVINFO_DEBUG("sensor reg 0x%x = 0x%x\n", hw->feature.parameter[di * 2],
                hw->feature.parameter[2 * di + 1]);
        }

    } else {
        pr_info("parse sar sensor reg failed\n");
    }

}

static void parse_down_sar_sensor_dts(struct sensor_hw* hw, struct device_node *ch_node)
{
    int di = 0;
    int rc = 0;
    int value = 0;
    rc = of_property_read_u32(ch_node, "parameter-number", &value);

    if (!rc && value > 0 && value < PARAMETER_NUM) {
        rc = of_property_read_u32_array(ch_node,
                "sensor-reg", &hw->feature.parameter[0], value);

        for (di = 0; di < value / 2; di++) {
            SENSOR_DEVINFO_DEBUG("sensor reg 0x%x = 0x%x\n", hw->feature.parameter[di * 2],
                hw->feature.parameter[2 * di + 1]);
        }

    } else {
        pr_info("parse down-sar sensor reg failed\n");
    }

}

static void parse_cct_sensor_dts(struct sensor_hw *hw, struct device_node *ch_node)
{
    int value = 0;
    int rc = 0;
    int di = 0;
    char *feature[] = {
        "decoupled-driver",
        "publish-sensors",
        "is-ch-dri",
        "timer-size",
        "fac-cali-sensor"
    };

    char *para[] = {
        "para-matrix",
        "atime",
        "first-atime",
        "fac-cali-atime",
        "first-again",
        "fac-cali-again",
        "fd-time",
        "fac-cali-fd-time",
        "first-fd-gain",
        "fac-cali-fd-gain"
    };

    hw->feature.feature[0] = 1;//default use decoupled driver oplus_cct

    for (di = 0; di < ARRAY_SIZE(feature); di++) {
        rc = of_property_read_u32(ch_node, feature[di], &value);

        if (!rc) {
            hw->feature.feature[di] = value;
        }

        SENSOR_DEVINFO_DEBUG("cct_feature[%d] : %d\n", di, hw->feature.feature[di]);
    }

    for (di = 0; di < ARRAY_SIZE(para); di++) {
        rc = of_property_read_u32(ch_node, para[di], &value);

        if (!rc) {
            hw->feature.parameter[di] = value;
        }

        SENSOR_DEVINFO_DEBUG("cct_parameter[%d] : %d\n", di, hw->feature.parameter[di]);
    }
}

static void parse_cct_rear_sensor_dts(struct sensor_hw *hw, struct device_node *ch_node)
{
    int value = 0;
    int rc = 0;
    int di = 0;
    char *feature[] = {
        "decoupled-driver",
        "publish-sensors",
        "is-ch-dri",
        "timer-size",
        "fac-cali-sensor"
    };

    char *para[] = {
        "para-matrix",
        "atime",
        "first-atime",
        "fac-cali-atime",
        "first-again",
        "fac-cali-again",
        "fd-time",
        "fac-cali-fd-time",
        "first-fd-gain",
        "fac-cali-fd-gain"
    };

    hw->feature.feature[0] = 1;//default use decoupled driver oplus_cct

    for (di = 0; di < ARRAY_SIZE(feature); di++) {
        rc = of_property_read_u32(ch_node, feature[di], &value);

        if (!rc) {
            hw->feature.feature[di] = value;
        }

        SENSOR_DEVINFO_DEBUG("cct_feature[%d] : %d\n", di, hw->feature.feature[di]);
    }

    for (di = 0; di < ARRAY_SIZE(para); di++) {
        rc = of_property_read_u32(ch_node, para[di], &value);

        if (!rc) {
            hw->feature.parameter[di] = value;
        }

        SENSOR_DEVINFO_DEBUG("cct_parameter[%d] : %d\n", di, hw->feature.parameter[di]);
    }
}

static void parse_accelerometer_sensor_dts(struct sensor_hw *hw, struct device_node *ch_node)
{
    int value = 0;
    int rc = 0;
    int di = 0;
    char *feature[] = {
        "use-sois"
    };

    hw->feature.feature[0] = 0;//default not use s-ois

    for (di = 0; di < ARRAY_SIZE(feature); di++) {
        rc = of_property_read_u32(ch_node, feature[di], &value);

        if (!rc) {
            hw->feature.feature[di] = value;
        }

        SENSOR_DEVINFO_DEBUG("gsensor_feature[%d] : %d\n", di, hw->feature.feature[di]);
    }
}

static void parse_each_physical_sensor_dts(struct sensor_hw* hw, struct device_node *ch_node)
{
    if (0 == strncmp(ch_node->name, "msensor", 7)) {
        parse_magnetic_sensor_dts(hw, ch_node);
    } else if (0 == strncmp(ch_node->name, "psensor", 7)) {
        parse_proximity_sensor_dts(hw, ch_node);
    } else if (0 == strncmp(ch_node->name, "lsensor", 7)) {
        parse_light_sensor_dts(hw, ch_node);
    } else if (0 == strncmp(ch_node->name, "ssensor", 7)) {
        parse_sar_sensor_dts(hw, ch_node);
    } else if (0 == strncmp(ch_node->name, "cctsensor", 7)) {
        parse_cct_sensor_dts(hw, ch_node);
    } else if (0 == strncmp(ch_node->name, "cctrsensor", 7)) {
        parse_cct_rear_sensor_dts(hw, ch_node);
    } else if (0 == strncmp(ch_node->name, "sdsensor", 7)) {
        parse_down_sar_sensor_dts(hw, ch_node);
    } else if (0 == strncmp(ch_node->name, "lrsensor", 7)) {
        parse_light_rear_sensor_dts(hw, ch_node);
    } else if (0 == strncmp(ch_node->name, "gsensor", 7)) {
        parse_accelerometer_sensor_dts(hw, ch_node);
    } else {
        //do nothing
    }

}

static void parse_pickup_sensor_dts(struct sensor_algorithm *algo, struct device_node *ch_node)
{
    int rc = 0;
    int value = 0;
    rc = of_property_read_u32(ch_node, "is-need-prox", &value);

    if (!rc) {
        algo->feature[0] = value;
    }

    rc = of_property_read_u32(ch_node, "prox-type", &value);

    if (!rc) {
        algo->parameter[0] = value;
    }

    SENSOR_DEVINFO_DEBUG("is-need-prox: %d, prox-type: %d\n",
        algo->feature[0], algo->parameter[0]);
}

static void parse_lux_aod_sensor_dts(struct sensor_algorithm *algo, struct device_node *ch_node)
{
    int rc = 0;
    int value = 0;
    rc = of_property_read_u32(ch_node, "thrd-low", &value);

    if (!rc) {
        algo->parameter[0] = value;
    }

    rc = of_property_read_u32(ch_node, "thrd-high", &value);

    if (!rc) {
        algo->parameter[1] = value;
    }

    rc = of_property_read_u32(ch_node, "als-type", &value);

    if (!rc) {
        algo->parameter[2] = value;
    }

    SENSOR_DEVINFO_DEBUG("thrd-low: %d, thrd-high: %d, als-type: %d\n",
        algo->parameter[0], algo->parameter[1], algo->parameter[2]);

}

static void parse_fp_display_sensor_dts(struct sensor_algorithm *algo, struct device_node *ch_node)
{
    int rc = 0;
    int value = 0;
    rc = of_property_read_u32(ch_node, "prox-type", &value);

    if (!rc) {
        algo->parameter[0] = value;
    }

    SENSOR_DEVINFO_DEBUG("prox-type :%d\n", algo->parameter[0]);
}

static void parse_each_virtual_sensor_dts(struct sensor_algorithm *algo, struct device_node * ch_node)
{
    if (0 == strncmp(ch_node->name, "pickup", 6)) {
        parse_pickup_sensor_dts(algo, ch_node);
    } else if (0 == strncmp(ch_node->name, "lux_aod", 6)) {
        parse_lux_aod_sensor_dts(algo, ch_node);
    } else if (0 == strncmp(ch_node->name, "fp_display", 6)) {
        parse_fp_display_sensor_dts(algo, ch_node);
    } else {
        // do nothing
    }

}

static void oplus_sensor_parse_dts(struct device_node *node, struct sensor_info *chip)
{
    int rc = 0;
    int value = 0;
    bool is_virtual_sensor = false;
    struct device_node *ch_node = NULL;
    int sensor_type = 0;
    int sensor_index = 0;
    struct sensor_hw *hw = NULL;
    struct sensor_algorithm *algo = NULL;
    pr_info("start \n");

    for_each_child_of_node(node, ch_node) {
        is_virtual_sensor = false;

        if (of_property_read_bool(ch_node, "is-virtual-sensor")) {
            is_virtual_sensor = true;
        }

        rc = of_property_read_u32(ch_node, "sensor-type", &value);

        if (rc || (is_virtual_sensor && value >= SENSOR_ALGO_NUM)
            || value >= SENSORS_NUM) {
            pr_info("parse sensor type failed!\n");
            continue;
        } else {
            sensor_type = value;
        }

        if (!is_virtual_sensor) {
            chip->s_vector[sensor_type].sensor_id = sensor_type;
            rc = of_property_read_u32(ch_node, "sensor-index", &value);

            if (rc || value >= SOURCE_NUM) {
                pr_info("parse sensor index failed!\n");
                continue;
            } else {
                sensor_index = value;
            }

            hw = &chip->s_vector[sensor_type].hw[sensor_index];
            parse_physical_sensor_common_dts(hw, ch_node);
            SENSOR_DEVINFO_DEBUG("chip->s_vector[%d].hw[%d] : sensor-name %d, \
                    bus-number %d, sensor-direction %d, \
                    irq-number %d\n",
                sensor_type, sensor_index,
                chip->s_vector[sensor_type].hw[sensor_index].sensor_name,
                chip->s_vector[sensor_type].hw[sensor_index].bus_number,
                chip->s_vector[sensor_type].hw[sensor_index].direction,
                chip->s_vector[sensor_type].hw[sensor_index].irq_number);
            parse_each_physical_sensor_dts(hw, ch_node);
        } else {
            chip->a_vector[sensor_type].sensor_id = sensor_type;
            SENSOR_DEVINFO_DEBUG("chip->a_vector[%d].sensor_id %d : sensor_type %d",
                sensor_type, chip->a_vector[sensor_type].sensor_id, sensor_type);
            algo = &chip->a_vector[sensor_type];
            parse_each_virtual_sensor_dts(algo, ch_node);
        }
    }//for_each_child_of_node
}

/* matches the size the boot firmware reserves for the item on lunaa */
static_assert(sizeof(struct sensor_info) == 6792);

static int oplus_sensor_devinfo_probe(struct platform_device *pdev)
{
    struct sensor_info *chip;
    size_t size = 0;
    int ret;

    chip = qcom_smem_get(QCOM_SMEM_HOST_ANY, SMEM_SENSOR, &size);
    if (PTR_ERR_OR_ZERO(chip) == -ENOENT) {
        ret = qcom_smem_alloc(QCOM_SMEM_HOST_ANY, SMEM_SENSOR, sizeof(*chip));
        if (ret && ret != -EEXIST)
            return dev_err_probe(&pdev->dev, ret, "failed to allocate SMEM item\n");

        chip = qcom_smem_get(QCOM_SMEM_HOST_ANY, SMEM_SENSOR, &size);
    }
    if (IS_ERR(chip))
        return dev_err_probe(&pdev->dev, PTR_ERR(chip), "failed to get SMEM item\n");

    if (size < sizeof(*chip))
        return dev_err_probe(&pdev->dev, -EINVAL, "SMEM item too small: %zu < %zu\n",
                             size, sizeof(*chip));

    memset(chip, 0, sizeof(*chip));
    oplus_sensor_parse_dts(pdev->dev.of_node, chip);

    dev_info(&pdev->dev, "filled SMEM item %d (%zu of %zu bytes)\n",
             SMEM_SENSOR, sizeof(*chip), size);

    return 0;
}

static const struct of_device_id oplus_sensor_devinfo_of_match[] = {
    { .compatible = "oplus,sensor-devinfo" },
    { }
};
MODULE_DEVICE_TABLE(of, oplus_sensor_devinfo_of_match);

static struct platform_driver oplus_sensor_devinfo_driver = {
    .probe = oplus_sensor_devinfo_probe,
    .driver = {
        .name = "oplus-sensor-devinfo",
        .of_match_table = oplus_sensor_devinfo_of_match,
    },
};
module_platform_driver(oplus_sensor_devinfo_driver);

MODULE_DESCRIPTION("OPLUS sensor description for the sensor DSP");
MODULE_LICENSE("GPL");
