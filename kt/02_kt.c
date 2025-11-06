#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/mutex.h>
#include <linux/string.h>

#define MAX_SIZE 100

static int kernel_buffer[MAX_SIZE];
static int int_size;
static char kernel_string[MAX_SIZE];

static dev_t dev_num;
static struct cdev my_cdev;
static struct class *my_class;

static int my_open(struct inode *inode, struct file *file)
{
    pr_info("driver opened\n");
    return 0;
}

static ssize_t my_read(struct file *file, char __user *buff, size_t size, loff_t *off)
{
    int max = kernel_buffer[0], min = kernel_buffer[0];
    int i, len;

    for (i = 0; i < int_size; i++) {
        if (max < kernel_buffer[i])
            max = kernel_buffer[i];
        if (min > kernel_buffer[i])
            min = kernel_buffer[i];
    }

    len = snprintf(kernel_string, sizeof(kernel_string),
                   "max: %d, min: %d\n", max, min);

    if (copy_to_user(buff, kernel_string, len))
        return -EFAULT;

    return len;
}

static ssize_t my_write(struct file *file, const char __user *buff, size_t size, loff_t *off)
{
    int_size = size / sizeof(int);

    if (int_size > MAX_SIZE)
        return -EINVAL;

    if (copy_from_user(kernel_buffer, buff, size))
        return -EFAULT;

    pr_info("Received %d integers from user\n", int_size);
    return size;
}

static struct file_operations my_fops = {
    .owner = THIS_MODULE,
    .open = my_open,
    .read = my_read,
    .write = my_write,
};

static int __init my_module_init(void)
{
    int ret;

    ret = alloc_chrdev_region(&dev_num, 0, 1, "my_driver");
    if (ret < 0)
        return ret;

    cdev_init(&my_cdev, &my_fops);
    cdev_add(&my_cdev, dev_num, 1);

    my_class = class_create( "my_class");
    device_create(my_class, NULL, dev_num, NULL, "my_device");

    pr_info("driver loaded\n");
    return 0;
}

static void __exit my_module_exit(void)
{
    device_destroy(my_class, dev_num);
    class_destroy(my_class);
    cdev_del(&my_cdev);
    unregister_chrdev_region(dev_num, 1);
    pr_info("driver removed\n");
}

module_init(my_module_init);
module_exit(my_module_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Subhash Swarna");
MODULE_DESCRIPTION("Min-Max character driver");

