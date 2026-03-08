#include <linux/init.h>
#include <linux/module.h>
#include <linux/i2c.h>
#include <linux/kernel.h>
#include <media/v4l2-device.h>
#include <media/v4l2-subdev.h>

#define CHIP_ID_REG_H 0x300A
#define CHIP_ID_REG_L 0x300B

#define OV5647_DEFAULT_WIDTH        640
#define OV5647_DEFAULT_HEIGHT       480
#define OV5647_DEFAULT_MBUS_CODE    MEDIA_BUS_FMT_SBGGR10_1X10

static int debug_mode = 0;

struct ov5647_device {
    struct i2c_client *client;
    struct regulator *avdd;
    struct v4l2_subdev sd;
    struct v4l2_mbus_framefmt fmt;
    struct media_pad pad;
};

static int ov5647_get_fmt(struct v4l2_subdev *sd,
                          struct v4l2_subdev_state *sd_state,
                          struct v4l2_subdev_format *format)
{
    struct ov5647_device *sensor = container_of(sd, struct ov5647_device, sd);
    format->format = sensor->fmt;
    return 0;
}

static int ov5647_set_fmt(struct v4l2_subdev *sd,
                          struct v4l2_subdev_state *sd_state,
                          struct v4l2_subdev_format *format)
{
    struct ov5647_device *sensor = container_of(sd, struct ov5647_device, sd);
    if (format->which == V4L2_SUBDEV_FORMAT_ACTIVE)
        sensor->fmt = format->format;
    format->format = sensor->fmt;
    return 0;
}

static int ov5647_enum_frame_size(struct v4l2_subdev *sd,
                                  struct v4l2_subdev_state *sd_state,
                                  struct v4l2_subdev_frame_size_enum *fse)
{
    // If the user asks for index 0, give them our default size
    if (fse->index > 0)
        return -EINVAL;

    // We only support this specific code for now
    if (fse->code != MEDIA_BUS_FMT_SBGGR10_1X10)
        return -EINVAL;

    fse->min_width = 640;
    fse->max_width = 640;
    fse->min_height = 480;
    fse->max_height = 480;

    return 0;
}

static const struct v4l2_subdev_core_ops ov5647_core_ops = {
    // We can add .s_power or .log_status later
};


static const struct v4l2_subdev_pad_ops ov5647_pad_ops = {
    .get_fmt        = ov5647_get_fmt,
    .set_fmt        = ov5647_set_fmt,
    .enum_frame_size = ov5647_enum_frame_size,
};

static const struct v4l2_subdev_ops ov5647_subdev_ops = {
    .core = &ov5647_core_ops,
    .pad  = &ov5647_pad_ops,
};

static int ov5647_i2c_read(struct i2c_client *client, u16 reg, u8 *val)
{
    u8 addr_buf[2];
    struct i2c_msg msg[2];
    int ret;

    addr_buf[0] = (reg >> 8) & 0xFF;
    addr_buf[1] = reg & 0xFF;

    msg[0].addr = client->addr;
    msg[0].flags = 0;
    msg[0].len = 2;               // 2 bytes since reading 16-bit address
    msg[0].buf = addr_buf;

    //Read the DATA from that register
    msg[1].addr = client->addr;
    msg[1].flags = I2C_M_RD;
    msg[1].len = 1;               // 1 bytes since register is only 8-bit
    msg[1].buf = val;

    ret = i2c_transfer(client->adapter, msg, 2);

    if (ret != 2) {
        dev_err(&client->dev, "Read failed at 0x%04x (ret: %d)\n", reg, ret);
        return (ret < 0) ? ret : -EIO;
    }

    return 0;
}


static int my_camera_write_reg(struct i2c_client *client, u16 reg, u8 val)
{
    u8 buf[3];
    struct i2c_msg msg;
    int ret;

    buf[0] = (reg >> 8) & 0xFF;
    buf[1] = reg & 0xFF;
    buf[2] = val;

    msg.addr = client->addr;
    msg.flags = 0;                // Write
    msg.len = 3;                  // Address(2) + Data(1)
    msg.buf = buf;

    ret = i2c_transfer(client->adapter, &msg, 1);

    if (ret != 1) {
        dev_err(&client->dev, "Write failed at 0x%04x (ret: %d)\n", reg, ret);
        return (ret < 0) ? ret : -EIO;
    }

    return 0;
}


static int my_camera_probe(struct i2c_client *client)
{
    struct ov5647_device *sensor;
    int ret;
    
    u8 reg_val = 0;
    if (debug_mode) {
        dev_info(&client->dev, "Debug mode is ON\n");
    }
    
    // 1. Allocate memory for our private structure
    sensor = devm_kzalloc(&client->dev, sizeof(*sensor), GFP_KERNEL);
    if (!sensor)
        return -ENOMEM;

    sensor->client = client;
    sensor->avdd = devm_regulator_get(&client->dev, "avdd"); // Matches "avdd-supply"
    if (IS_ERR(sensor->avdd)) return PTR_ERR(sensor->avdd);

    ret = regulator_enable(sensor->avdd);
    if (ret < 0) {
        dev_err(&client->dev, "Failed to enable regulator\n");
        return ret;
    }

    ret = ov5647_i2c_read(client, CHIP_ID_REG_L, &reg_val);
    if(ret){
        dev_err(&client->dev, "Could not read Chip ID! Check wiring.\n");
        return ret;
    }
    dev_info(&client->dev, "chip id L read: 0x%02x.\n", reg_val);
    
    ret = ov5647_i2c_read(client, CHIP_ID_REG_H, &reg_val);
    if(ret){
        dev_err(&client->dev, "Could not read Chip ID! Check wiring.\n");
        return ret;
    }
    
    /* Set default format */
    sensor->fmt.width      = OV5647_DEFAULT_WIDTH;
    sensor->fmt.height     = OV5647_DEFAULT_HEIGHT;
    sensor->fmt.code       = OV5647_DEFAULT_MBUS_CODE;
    sensor->fmt.field      = V4L2_FIELD_NONE;
    sensor->fmt.colorspace = V4L2_COLORSPACE_SRGB;
    
    v4l2_i2c_subdev_init(&sensor->sd, client, &ov5647_subdev_ops);
    sensor->sd.flags |= V4L2_SUBDEV_FL_HAS_DEVNODE;
    
    
    
    // Tell the media controller this is a camera sensor
    sensor->sd.entity.function = MEDIA_ENT_F_CAM_SENSOR;

    // Mark pad 0 as a SOURCE (data flows out toward Unicam)
    sensor->pad.flags = MEDIA_PAD_FL_SOURCE;

    // Register the entity with 1 pad
    ret = media_entity_pads_init(&sensor->sd.entity, 1, &sensor->pad);
    if (ret) {
        dev_err(&client->dev, "Failed to init media entity: %d\n", ret);
        goto err_regulator;
    }
    
    
    
    /*
    * Tells the v4l2 async framework: "I am ready, come claim me."
    *
    * Unicam has an async notifier watching for a subdev matching the
    * 'ovti,ov5647' DT node on its CSI-2 endpoint. When that match
    * fires, Unicam's .bound() callback runs and Unicam calls
    * v4l2_device_register_subdev() on our sd, pulling it into its
    * own v4l2_device.
    */
    ret = v4l2_async_register_subdev(&sensor->sd);
    if (ret) {
        dev_err(&client->dev, "Failed to async register subdev: %d\n", ret);
        return ret;
    }
    
    i2c_set_clientdata(client, sensor);

    dev_info(&client->dev, "chip id H read: 0x%02x.\n", reg_val);
    dev_info(&client->dev, "Camera driver probed successfully.\n");
    return 0;

err_regulator:
    regulator_disable(sensor->avdd);
    return ret;

}

static void my_camera_remove(struct i2c_client *client)
{
    struct ov5647_device *sensor = i2c_get_clientdata(client);
    v4l2_async_unregister_subdev(&sensor->sd);
    media_entity_cleanup(&sensor->sd.entity);
    if (sensor->avdd)
        regulator_disable(sensor->avdd);
    dev_info(&client->dev, "Goodbye World! Camera driver removed.\n");
}

static const struct i2c_device_id my_camera_id[] = {
    { "ov5647", 0 },
    { }
};
MODULE_DEVICE_TABLE(i2c, my_camera_id);

static const struct of_device_id my_camera_of_match[] = {
    { .compatible = "ovti,ov5647" },
    { }
};
MODULE_DEVICE_TABLE(of, my_camera_of_match);

static struct i2c_driver my_camera_driver = {
    .driver = {
        .name = "ov5647",
        .of_match_table = my_camera_of_match,
    },
    .probe = my_camera_probe,
    .remove = my_camera_remove,
    .id_table = my_camera_id,
};


module_i2c_driver(my_camera_driver);

module_param(debug_mode, int, 0644);
MODULE_PARM_DESC(debug_mode, "Enable verbose debugging (0=disabled, 1=enabled)");

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Your Name");
MODULE_DESCRIPTION("A Hello World Camera Driver");
