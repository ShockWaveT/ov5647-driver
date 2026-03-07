#include <linux/init.h>
#include <linux/module.h>
#include <linux/i2c.h>
#include <linux/kernel.h>
#include <media/v4l2-device.h>
#include <media/v4l2-subdev.h>

#define CHIP_ID_REG_H 0x300A
#define CHIP_ID_REG_L 0x300B

static int debug_mode = 0;

struct ov5647_device {
    struct i2c_client *client;
    struct regulator *avdd;
    struct v4l2_subdev sd;
};

static const struct v4l2_subdev_core_ops ov5647_core_ops = {
    // We can add .s_power or .log_status later
};

static const struct v4l2_subdev_ops ov5647_subdev_ops = {
    .core = &ov5647_core_ops,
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
    
    v4l2_i2c_subdev_init(&sensor->sd, client, &ov5647_subdev_ops);
    sensor->sd.flags |= V4L2_SUBDEV_FL_HAS_DEVNODE;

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
    
    i2c_set_clientdata(client, sensor);

    dev_info(&client->dev, "chip id H read: 0x%02x.\n", reg_val);
    dev_info(&client->dev, "Camera driver probed successfully.\n");
    return 0;
}

static void my_camera_remove(struct i2c_client *client)
{
    struct ov5647_device *sensor = i2c_get_clientdata(client);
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
