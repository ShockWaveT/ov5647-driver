#include <linux/init.h>
#include <linux/module.h>
#include <linux/i2c.h>
#include <linux/kernel.h>

static int debug_mode = 0;

// This function runs when the device is detected
static int my_camera_probe(struct i2c_client *client)
{
    if (debug_mode) {
        dev_info(&client->dev, "Debug mode is ON\n");
    }
    dev_info(&client->dev, "Hello World! Camera driver probed successfully.\n");
    return 0;
}

// This function runs when the device is removed
static void my_camera_remove(struct i2c_client *client)
{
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
